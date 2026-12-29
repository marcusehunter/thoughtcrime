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
    st = tc_client_cmd(c, "HELLO\t1\tplayer", reply, sizeof(reply));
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
    size_t len, got = 0;
    int n, list;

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
    /* Read to the end of the reply: one line, or a list closed by ".". */
    list = strcmp(cmd_line, "WHY") == 0 || strncmp(cmd_line, "TOP", 3) == 0 ||
           strcmp(cmd_line, "QUEUE\tlist") == 0;
    for (;;) {
        int fd = c->fd, ready = 0;
        if (tc_ipc_wait_readable(&fd, &ready, 1, 3000) < 0 || !ready) break;
        n = tc_ipc_read(c->fd, reply_buf + got, reply_cap - 1u - got);
        if (n <= 0) break;
        got += (size_t)n;
        reply_buf[got] = '\0';
        if (got + 1u >= reply_cap) return TC_ERR_OVERFLOW;
        if (reply_buf[got - 1u] != '\n') continue;
        if (!list || strncmp(reply_buf, "ERR", 3) == 0 ||
            (got >= 3 && strcmp(reply_buf + got - 3, "\n.\n") == 0)) return TC_OK;
    }
    reply_buf[0] = '\0';
    return TC_ERR_IO;
}
