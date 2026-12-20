#ifndef FUN_IPC_H
#define FUN_IPC_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct FunIPCServer FunIPCServer;

/* Create a non-blocking Unix domain socket server at ${XDG_RUNTIME_DIR:-/tmp}/<sock_name>. */
FunIPCServer *fun_ipc_create(const char *sock_name);

/* Non-blocking poll for one client command. Returns true if a command was read into cmd_out.
 * Caller must call fun_ipc_reply(*client_fd_out, json_line) when true. */
bool fun_ipc_poll(FunIPCServer *srv, char *cmd_out, size_t cmd_cap, int *client_fd_out);

/* Listening socket fd for external poll() loops, or -1 if unavailable. */
int  fun_ipc_fd(const FunIPCServer *srv);

/* Write "<json_line>\n" to client_fd and close it. */
void fun_ipc_reply(int client_fd, const char *json_line);

/* Close and unlink the socket, freeing srv. */
void fun_ipc_destroy(FunIPCServer *srv);

#ifdef __cplusplus
}
#endif

#endif /* FUN_IPC_H */
