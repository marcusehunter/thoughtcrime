/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "ui/tc_client.h"

#include <stdio.h>
#include <string.h>

tc_status tc_client_connect(tc_client *c, const char *socket_path) {
    char reply[256];
    tc_status st;
    if (c == NULL || socket_path == NULL) return TC_ERR_INVALID;
    c->fd = tc_ipc_connect(socket_path);
    if (c->fd < 0) return TC_ERR_NOT_FOUND;
    st = tc_client_cmd(c, "HELLO\t1", reply, sizeof(reply));
    if (st != TC_OK || strncmp(reply, "OK\t1\t", 5) != 0) {
        tc_client_close(c);
        return TC_ERR_INVALID;
    }
    return TC_OK;
}

void tc_client_close(tc_client *c) {
    if (c == NULL) return;
    if (c->fd >= 0) {
        tc_ipc_close(c->fd);
        c->fd = -1;
    }
}

tc_status tc_client_cmd(tc_client *c, const char *cmd_line,
                        char *reply_buf, size_t reply_cap) {
    char send_buf[4096];
    size_t len;
    int n;

    if (c == NULL || c->fd < 0 || cmd_line == NULL ||
        reply_buf == NULL || reply_cap == 0) {
        return TC_ERR_INVALID;
    }
    len = strlen(cmd_line);
    if (len + 2u > sizeof(send_buf)) return TC_ERR_OVERFLOW;
    memcpy(send_buf, cmd_line, len);
    send_buf[len] = '\n';
    send_buf[len + 1u] = '\0';

    if (tc_ipc_write_all(c->fd, send_buf, len + 1u) != 0) {
        return TC_ERR_IO;
    }
    n = tc_ipc_read(c->fd, reply_buf, reply_cap - 1u);
    if (n <= 0) {
        reply_buf[0] = '\0';
        return TC_ERR_IO;
    }
    reply_buf[n] = '\0';
    return TC_OK;
}
