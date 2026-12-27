/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#ifndef TC_CLIENT_H
#define TC_CLIENT_H

/*
 * Thin moart protocol v1 client for tpd.
 */

#include "platform/tc_platform.h"

#include <stddef.h>

typedef struct tc_client {
    int fd;
} tc_client;

tc_status tc_client_connect(tc_client *c, const char *socket_path);
void tc_client_close(tc_client *c);
tc_status tc_client_cmd(tc_client *c, const char *cmd_line,
                        char *reply_buf, size_t reply_cap);

#endif /* TC_CLIENT_H */
