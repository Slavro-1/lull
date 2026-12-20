"""Login-scoped coordination in the user's private runtime directory."""
import contextlib
import fcntl
import hashlib
import json
import os
from pathlib import Path
import time
import uuid


class Runtime:
    def __init__(self, display):
        key = hashlib.sha256(display.encode()).hexdigest()[:16]
        self.unit = 'lull-idle-' + key
        root = Path(os.getenv('XDG_RUNTIME_DIR') or f'/run/user/{os.getuid()}')
        st = root.stat()
        if st.st_uid != os.getuid() or st.st_mode & 0o077:
            raise OSError('a private XDG_RUNTIME_DIR is required')
        self.path = root / self.unit
        self.path.mkdir(mode=0o700, exist_ok=True)

    @contextlib.contextmanager
    def claim(self, name):
        # Never unlink a lock inode while another process can hold it.
        with (self.path / name).open('a+') as stream:
            try:
                fcntl.flock(stream, fcntl.LOCK_EX | fcntl.LOCK_NB)
            except BlockingIOError:
                yield None
                return
            yield stream

    def holder(self, name):
        try:
            with (self.path / name).open() as stream:
                try:
                    fcntl.flock(stream, fcntl.LOCK_SH | fcntl.LOCK_NB)
                except BlockingIOError:
                    return stream.read().strip()
        except FileNotFoundError:
            pass
        return None

    def publish(self, state):
        tmp = self.path / 'state.tmp'
        tmp.write_text(json.dumps(state))
        tmp.replace(self.path / 'state')

    @property
    def saver_ready_file(self):
        return self.path / 'saver.ready'

    def state(self):
        if self.holder('watcher') is None:
            return {}
        try:
            return json.loads((self.path / 'state').read_text())
        except FileNotFoundError:
            return {}

    def pause(self, minutes):
        mins = float(minutes)
        if not (0 < mins <= 1440):
            raise ValueError('pause minutes must be between 0.1 and 1440')
        until = time.time() + max(0.1, mins) * 60.0
        tmp = self.path / 'paused.tmp'
        tmp.write_text(f'{until:.3f}\n')
        tmp.replace(self.path / 'paused_until')
        return until

    def pause_indefinite(self):
        tmp = self.path / 'paused.tmp'
        tmp.write_text('indefinite\n')
        tmp.replace(self.path / 'paused_until')

    def is_paused_indefinite(self):
        path = self.path / 'paused_until'
        try:
            return path.read_text().strip().lower() == 'indefinite'
        except (FileNotFoundError, OSError):
            return False

    def resume(self):
        (self.path / 'paused_until').unlink(missing_ok=True)

    def paused_remaining(self):
        path = self.path / 'paused_until'
        try:
            raw = path.read_text().strip()
        except (FileNotFoundError, OSError):
            return 0.0
        if raw.lower() == 'indefinite':
            return float('inf')
        try:
            until = float(raw)
        except ValueError:
            return 0.0
        rem = until - time.time()
        if rem <= 0:
            path.unlink(missing_ok=True)
            return 0.0
        return rem

    def test(self):
        if self.holder('watcher') is None:
            print('No watcher in this login. Enable idle in lull-config and log in again.')
            return 1
        with self.claim('test') as stream:
            if stream is None:
                print('Another idle test is running.')
                return 1
            token = uuid.uuid4().hex
            stream.truncate(0)
            stream.write(token)
            stream.flush()
            print('Leave input untouched until the test prompts you to dismiss the saver.', flush=True)
            deadline = time.monotonic() + 120
            last = ''
            while time.monotonic() < deadline:
                state = self.state()
                if self.holder('watcher') is None:
                    print('Watcher stopped. Check lull-idle --diagnose.')
                    return 1
                if state.get('test') == token:
                    message = state['result']
                    if message != last:
                        print(time.strftime('%T'), message, flush=True)
                        last = message
                    if message.startswith(('PASS:', 'FAIL:')) and state.get('threshold') == state['minutes'] * 60:
                        return int(message.startswith('FAIL:'))
                time.sleep(.2)
            print('Test timed out. Check lull-idle --diagnose for blockers.')
            return 1
