"""Unit tests for lull_app.updater (versioning, SHA-256 verification, caching, offline guard)."""
from __future__ import annotations

import hashlib
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from lull_app import qt_bridge, updater


class UpdaterTests(unittest.TestCase):
    def test_parse_and_compare_versions(self):
        self.assertEqual(updater.parse_version('v1.2.3'), (1, 2, 3))
        self.assertEqual(updater.parse_version('1.1.1'), (1, 1, 1))
        self.assertTrue(updater.is_newer_version('v1.1.2', '1.1.1'))
        self.assertTrue(updater.is_newer_version('1.2.0', '1.1.9'))
        self.assertFalse(updater.is_newer_version('v1.1.1', '1.1.1'))
        self.assertFalse(updater.is_newer_version('1.0.9', '1.1.1'))

    def test_verify_sha256_strict(self):
        with tempfile.TemporaryDirectory() as tmp:
            pkg = Path(tmp) / 'lull_1.2.0_amd64.deb'
            payload = b'lull-release-test-payload'
            pkg.write_bytes(payload)
            good_hash = hashlib.sha256(payload).hexdigest()
            manifest = f'{good_hash}  lull_1.2.0_amd64.deb\n'
            self.assertEqual(updater.verify_sha256(pkg, manifest, 'lull_1.2.0_amd64.deb'), good_hash)

            bad_manifest = f'{"0" * 64}  lull_1.2.0_amd64.deb\n'
            with self.assertRaises(updater.UpdateError):
                updater.verify_sha256(pkg, bad_manifest, 'lull_1.2.0_amd64.deb')

            with self.assertRaises(updater.UpdateError):
                updater.verify_sha256(pkg, f'{good_hash}  other.deb\n', 'lull_1.2.0_amd64.deb')

    def test_trusted_url_guard(self):
        self.assertTrue(updater._is_trusted_download_url(
            'https://github.com/Slavro-1/lull/releases/download/v1.2.0/lull_1.2.0_amd64.deb'
        ))
        self.assertTrue(updater._is_trusted_download_url(
            'https://objects.githubusercontent.com/github-production-release-asset/12345'
        ))
        self.assertFalse(updater._is_trusted_download_url('http://github.com/Slavro-1/lull/releases/x'))
        self.assertFalse(updater._is_trusted_download_url('https://evil.example.com/lull.deb'))

    def test_offline_mode_makes_zero_network_calls(self):
        called = False

        def fail_fetch(*_args, **_kwargs):
            nonlocal called
            called = True
            raise AssertionError('Should not hit network when LULL_OFFLINE=1')

        with tempfile.TemporaryDirectory() as tmp, patch.dict(os.environ, {'LULL_OFFLINE': '1'}):
            res = updater.check_for_updates(force=True, cache_dir=Path(tmp), fetcher=fail_fetch)
        self.assertFalse(called)
        self.assertEqual(res['state'], 'offline')
        self.assertFalse(res['available'])

    def test_release_detection_and_caching(self):
        calls: list[tuple[str, str]] = []

        def fake_fetch(url: str, etag: str, _timeout: float):
            calls.append((url, etag))
            if url == updater.RELEASES_API:
                if etag == '"rel-v120"':
                    return 304, None, etag
                return 200, {
                    'tag_name': 'v1.2.0',
                    'html_url': 'https://github.com/Slavro-1/lull/releases/tag/v1.2.0',
                    'body': '## Highlights\n- Smooth in-app updates with SHA-256 verification\n',
                    'assets': [
                        {
                            'name': 'lull_1.2.0_amd64.deb',
                            'browser_download_url': 'https://github.com/Slavro-1/lull/releases/download/v1.2.0/lull_1.2.0_amd64.deb',
                        },
                        {
                            'name': 'SHA256SUMS',
                            'browser_download_url': 'https://github.com/Slavro-1/lull/releases/download/v1.2.0/SHA256SUMS',
                        },
                    ],
                }, '"rel-v120"'
            return 200, {
                'sha': 'abcdef1234567890',
                'html_url': 'https://github.com/Slavro-1/lull/commit/abcdef1',
                'commit': {'message': 'Add in-app updater\n\nBody'},
            }, '"cmt-1"'

        fake_install = {
            'method': 'deb',
            'label': 'Debian package (.deb)',
            'root': '/usr/lib/lull',
            'arch': 'x86_64',
            'can_auto_install': True,
            'needs_auth': True,
            'local_commit': '',
            'branch': '',
        }
        with tempfile.TemporaryDirectory() as tmp, \
                patch.dict(os.environ, {'LULL_OFFLINE': ''}), \
                patch.object(updater, 'detect_install_method', return_value=fake_install):
            res = updater.check_for_updates(force=True, cache_dir=Path(tmp), current_version='1.1.1', fetcher=fake_fetch)
            self.assertTrue(res['available'])
            self.assertEqual(res['state'], 'available')
            self.assertEqual(res['latest_version'], '1.2.0')
            self.assertEqual(res['asset_name'], 'lull_1.2.0_amd64.deb')
            self.assertTrue(res['can_auto_install'])
            self.assertIn('SHA-256', res['summary'])
            self.assertEqual(len(calls), 2)

            # Cached call within 6h hits zero network requests
            cached_res = updater.check_for_updates(force=False, cache_dir=Path(tmp), current_version='1.1.1', fetcher=fake_fetch)
            self.assertTrue(cached_res['available'])
            self.assertEqual(len(calls), 2)

            # Forced re-check sends ETag and handles HTTP 304 cleanly
            etag_res = updater.check_for_updates(force=True, cache_dir=Path(tmp), current_version='1.1.1', fetcher=fake_fetch)
            self.assertTrue(etag_res['available'])
            self.assertEqual(calls[2][1], '"rel-v120"')

    def test_qt_bridge_init_includes_update_and_version(self):
        with patch.dict(os.environ, {'LULL_QT_BRIDGE_NO_LIVE': '1'}):
            resp = qt_bridge.handle_request({'id': 1, 'op': 'init'})
        self.assertTrue(resp['ok'])
        self.assertIn('app_version', resp)
        self.assertIn('update', resp)
        self.assertIn('install_method', resp['update'])


if __name__ == '__main__':
    unittest.main()
