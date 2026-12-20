#include "ipc.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

struct FunIPCServer {
    int  fd;
    char path[256];
};

static bool build_sock_path(const char *sock_name, char *out, size_t cap) {
    if (!sock_name || !*sock_name) return false;
    const char *rt = getenv("XDG_RUNTIME_DIR");
    if (!rt || !*rt) rt = "/tmp";
    int n = snprintf(out, cap, "%s/%s", rt, sock_name);
    return n > 0 && (size_t)n < cap;
}

FunIPCServer *fun_ipc_create(const char *sock_name) {
    char path[256];
    if (!build_sock_path(sock_name, path, sizeof path)) return NULL;

    struct sockaddr_un addr;
    if (strlen(path) >= sizeof addr.sun_path) return NULL;
    memset(&addr, 0, sizeof addr);
    addr.sun_family = AF_UNIX;
    snprintf(addr.sun_path, sizeof addr.sun_path, "%s", path);

    struct stat st;
    if (lstat(path, &st) == 0) {
        int probe = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (probe >= 0) {
            if (connect(probe, (struct sockaddr *)&addr, sizeof addr) == 0) {
                close(probe);
                return NULL;
            }
            close(probe);
            unlink(path);
        }
    }

    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return NULL;

    if (bind(fd, (struct sockaddr *)&addr, sizeof addr) != 0) {
        close(fd);
        return NULL;
    }
    chmod(path, 0600);
    if (listen(fd, 16) != 0) {
        close(fd);
        unlink(path);
        return NULL;
    }

    int flags = fcntl(fd, F_GETFL, 0);
    if (flags >= 0) fcntl(fd, F_SETFL, flags | O_NONBLOCK);

    FunIPCServer *srv = calloc(1, sizeof *srv);
    if (!srv) {
        close(fd);
        unlink(path);
        return NULL;
    }
    srv->fd = fd;
    snprintf(srv->path, sizeof srv->path, "%s", path);
    return srv;
}

bool fun_ipc_poll(FunIPCServer *srv, char *cmd_out, size_t cmd_cap, int *client_fd_out) {
    if (!srv || srv->fd < 0 || !cmd_out || cmd_cap < 2 || !client_fd_out) return false;
    *client_fd_out = -1;

    int cfd = accept(srv->fd, NULL, NULL);
    if (cfd < 0) return false;
    int cflags = fcntl(cfd, F_GETFD, 0);
    if (cflags >= 0) fcntl(cfd, F_SETFD, cflags | FD_CLOEXEC);

    size_t pos = 0;
    struct pollfd pfd = { .fd = cfd, .events = POLLIN, .revents = 0 };
    bool got_nl = false;
    for (int tries = 0; tries < 3 && pos + 1 < cmd_cap && !got_nl; ++tries) {
        int pr = poll(&pfd, 1, 5);
        if (pr <= 0) break;
        ssize_t n = read(cfd, cmd_out + pos, cmd_cap - 1 - pos);
        if (n <= 0) break;
        for (ssize_t i = 0; i < n; ++i) {
            if (cmd_out[pos + (size_t)i] == '\n') {
                pos += (size_t)i;
                got_nl = true;
                break;
            }
        }
        if (!got_nl) pos += (size_t)n;
    }
    cmd_out[pos] = '\0';
    while (pos > 0 && (cmd_out[pos - 1] == '\r' || cmd_out[pos - 1] == '\n' ||
                       cmd_out[pos - 1] == ' ' || cmd_out[pos - 1] == '\t')) {
        cmd_out[--pos] = '\0';
    }
    if (pos == 0) {
        close(cfd);
        return false;
    }
    *client_fd_out = cfd;
    return true;
}

void fun_ipc_reply(int client_fd, const char *json_line) {
    if (client_fd < 0) return;
    if (json_line && *json_line) {
        size_t len = strlen(json_line);
        size_t off = 0;
        while (off < len) {
            ssize_t w = send(client_fd, json_line + off, len - off, MSG_NOSIGNAL);
            if (w <= 0) break;
            off += (size_t)w;
        }
        const char nl = '\n';
        (void)send(client_fd, &nl, 1, MSG_NOSIGNAL);
    }
    close(client_fd);
}

int fun_ipc_fd(const FunIPCServer *srv) {
    return srv ? srv->fd : -1;
}

void fun_ipc_destroy(FunIPCServer *srv) {
    if (!srv) return;
    if (srv->fd >= 0) close(srv->fd);
    if (srv->path[0]) unlink(srv->path);
    free(srv);
}
