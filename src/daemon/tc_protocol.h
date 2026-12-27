/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#ifndef TC_PROTOCOL_H
#define TC_PROTOCOL_H

/*
 * Pure UTF-8 tab-separated protocol dispatcher (see docs/API.md).
 * Zero socket/OS dependencies: reusable on Unix sockets, Windows named pipes,
 * and Cardputer in-memory queues.
 */

#include "daemon/tc_state.h"

#include <stddef.h>
#include <stdint.h>

#define TC_PROTO_VERSION  1
#define TC_PROTO_LINE_MAX 4096

typedef struct tc_proto_result {
    char reply[TC_PROTO_LINE_MAX]; /* response line(s), newline-terminated */
    char event[256];               /* optional EV line to broadcast (or "") */
    int subscribe;                 /* 1 if client issued SUBSCRIBE */
    int quit;                      /* 1 if client issued QUIT */
    int reload;                    /* 1 if client issued RELOAD */
    int state_dirty;               /* 1 if persistent state changed */
} tc_proto_result;

typedef uint32_t (*tc_reload_fn)(void *userdata);

/* Processes one line (without trailing \n). Always produces valid reply. */
void tc_proto_handle(tc_player_state *state, const char *line,
                     tc_reload_fn reload_cb, void *reload_ud,
                     tc_proto_result *out);

#endif /* TC_PROTOCOL_H */
