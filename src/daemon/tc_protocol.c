/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "daemon/tc_protocol.h"

#include "common/tc_version.h"

#include <errno.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int split_tabs(char *buf, char **fields, int max_fields) {
    int n = 0;
    char *p = buf;
    if (buf[0] == '\0') return 0;
    while (n < max_fields) {
        char *tab = strchr(p, '\t');
        fields[n++] = p;
        if (tab == NULL) break;
        *tab = '\0';
        p = tab + 1;
    }
    return n;
}

static void set_err(tc_proto_result *out, const char *code, const char *msg) {
    snprintf(out->reply, sizeof(out->reply), "ERR\t%s\t%s\n", code, msg);
}

static int parse_long_strict(const char *s, long *out) {
    char *end = NULL;
    long v;
    if (s == NULL || s[0] == '\0') return 0;
    if ((*s < '0' || *s > '9') && *s != '-') return 0;
    errno = 0;
    v = strtol(s, &end, 10);
    if (errno == ERANGE || end == s || *end != '\0') return 0;
    *out = v;
    return 1;
}

static int parse_u64_strict(const char *s, uint64_t *out) {
    char *end = NULL;
    unsigned long long v;
    if (s == NULL || s[0] < '0' || s[0] > '9') return 0;
    errno = 0;
    v = strtoull(s, &end, 10);
    if (errno == ERANGE || end == s || *end != '\0') return 0;
    *out = (uint64_t)v;
    return 1;
}

static int parse_float_strict(const char *s, float *out) {
    char *end = NULL;
    double v;
    if (s == NULL || s[0] == '\0') return 0;
    errno = 0;
    v = strtod(s, &end);
    if (errno == ERANGE || end == s || *end != '\0' ||
        !isfinite(v) || v < -FLT_MAX || v > FLT_MAX) return 0;
    *out = (float)v;
    return 1;
}

void tc_proto_handle(tc_player_state *s, const char *line,
                     tc_reload_fn reload_cb, void *reload_ud,
                     tc_proto_result *out) {
    char copy[TC_PROTO_LINE_MAX];
    char *f[8];
    int nf;
    size_t len;
    const char *cmd;

    if (out == NULL) return;
    memset(out, 0, sizeof(*out));
    if (s == NULL || line == NULL) {
        set_err(out, "INTERNAL", "null state or input");
        return;
    }
    len = strlen(line);
    if (len >= sizeof(copy)) {
        set_err(out, "TOO_LONG", "line exceeds 4096 bytes");
        return;
    }
    memcpy(copy, line, len + 1);
    while (len > 0 && (copy[len - 1] == '\n' || copy[len - 1] == '\r')) {
        copy[--len] = '\0';
    }
    nf = split_tabs(copy, f, 8);
    if (nf == 0 || f[0][0] == '\0') {
        set_err(out, "BAD_CMD", "empty command");
        return;
    }
    cmd = f[0];

    if (strcmp(cmd, "HELLO") == 0) {
        long v = 0;
        if (nf < 2 || !parse_long_strict(f[1], &v) || v != TC_PROTO_VERSION) {
            set_err(out, "BAD_VERSION", "expected protocol version 1");
            return;
        }
        snprintf(out->reply, sizeof(out->reply), "OK\t%d\t%s\t%s\n",
                 TC_PROTO_VERSION, TC_MOTH_NAME, TC_VERSION);
    } else if (strcmp(cmd, "STATUS") == 0) {
        snprintf(out->reply, sizeof(out->reply),
                 "OK\t%s\t%u\t%llu\t%d\t%s\t%s\t%s\t%.2f\t%d\n",
                 tc_play_state_str(s->play_state),
                 (unsigned int)s->current_idx,
                 (unsigned long long)s->pos_ms,
                 s->volume,
                 tc_shuffle_str(s->shuffle),
                 tc_repeat_str(s->repeat),
                 s->lift_mode ? "lift" : "match",
                 (double)s->focus,
                 s->private_mode ? 1 : 0);
    } else if (strcmp(cmd, "SUBSCRIBE") == 0) {
        out->subscribe = 1;
        snprintf(out->reply, sizeof(out->reply), "OK\n");
    } else if (strcmp(cmd, "PLAY") == 0) {
        if (nf >= 2) {
            uint64_t idx = 0;
            if (!parse_u64_strict(f[1], &idx) || idx > UINT32_MAX) {
                set_err(out, "BAD_ARG", "invalid track index");
                return;
            }
            s->current_idx = (uint32_t)idx;
            s->pos_ms = 0;
        }
        s->play_state = TC_PLAY_PLAYING;
        out->state_dirty = 1;
        snprintf(out->event, sizeof(out->event), "EV\tSTATE\tplaying\n");
        snprintf(out->reply, sizeof(out->reply), "OK\n");
    } else if (strcmp(cmd, "PAUSE") == 0) {
        s->play_state = TC_PLAY_PAUSED;
        out->state_dirty = 1;
        snprintf(out->event, sizeof(out->event), "EV\tSTATE\tpaused\n");
        snprintf(out->reply, sizeof(out->reply), "OK\n");
    } else if (strcmp(cmd, "TOGGLE") == 0) {
        s->play_state = (s->play_state == TC_PLAY_PLAYING)
                            ? TC_PLAY_PAUSED
                            : TC_PLAY_PLAYING;
        out->state_dirty = 1;
        snprintf(out->event, sizeof(out->event), "EV\tSTATE\t%s\n",
                 tc_play_state_str(s->play_state));
        snprintf(out->reply, sizeof(out->reply), "OK\t%s\n",
                 tc_play_state_str(s->play_state));
    } else if (strcmp(cmd, "STOP") == 0) {
        s->play_state = TC_PLAY_STOPPED;
        s->pos_ms = 0;
        out->state_dirty = 1;
        snprintf(out->event, sizeof(out->event), "EV\tSTATE\tstopped\n");
        snprintf(out->reply, sizeof(out->reply), "OK\n");
    } else if (strcmp(cmd, "NEXT") == 0) {
        if (s->queue_count > 0) {
            s->current_idx = s->queue[0];
            memmove(s->queue, s->queue + 1,
                    (size_t)(s->queue_count - 1u) * sizeof(s->queue[0]));
            s->queue_count--;
        } else {
            s->current_idx++;
        }
        s->pos_ms = 0;
        out->state_dirty = 1;
        snprintf(out->event, sizeof(out->event), "EV\tSTATE\t%s\n",
                 tc_play_state_str(s->play_state));
        snprintf(out->reply, sizeof(out->reply), "OK\t%u\n",
                 (unsigned int)s->current_idx);
    } else if (strcmp(cmd, "PREV") == 0) {
        if (s->current_idx > 0) s->current_idx--;
        s->pos_ms = 0;
        out->state_dirty = 1;
        snprintf(out->reply, sizeof(out->reply), "OK\t%u\n",
                 (unsigned int)s->current_idx);
    } else if (strcmp(cmd, "SEEK") == 0) {
        uint64_t ms = 0;
        if (nf < 2 || !parse_u64_strict(f[1], &ms)) {
            set_err(out, "BAD_ARG", "expected non-negative ms");
            return;
        }
        s->pos_ms = ms;
        out->state_dirty = 1;
        snprintf(out->reply, sizeof(out->reply), "OK\t%llu\n",
                 (unsigned long long)s->pos_ms);
    } else if (strcmp(cmd, "VOLUME") == 0) {
        long vol = 0;
        if (nf < 2 || !parse_long_strict(f[1], &vol) || vol < 0 || vol > 100) {
            set_err(out, "BAD_ARG", "expected volume 0..100");
            return;
        }
        s->volume = (int)vol;
        out->state_dirty = 1;
        snprintf(out->event, sizeof(out->event), "EV\tVOLUME\t%d\n", s->volume);
        snprintf(out->reply, sizeof(out->reply), "OK\t%d\n", s->volume);
    } else if (strcmp(cmd, "SHUFFLE") == 0) {
        if (nf < 2) { set_err(out, "BAD_ARG", "missing mode"); return; }
        if (strcmp(f[1], "off") == 0) s->shuffle = TC_SHUFFLE_OFF;
        else if (strcmp(f[1], "album") == 0) s->shuffle = TC_SHUFFLE_ALBUM;
        else if (strcmp(f[1], "plain") == 0) s->shuffle = TC_SHUFFLE_PLAIN;
        else if (strcmp(f[1], "smart") == 0) s->shuffle = TC_SHUFFLE_SMART;
        else { set_err(out, "BAD_ARG", "expected off|album|plain|smart"); return; }
        out->state_dirty = 1;
        snprintf(out->event, sizeof(out->event), "EV\tSHUFFLE\t%s\n", f[1]);
        snprintf(out->reply, sizeof(out->reply), "OK\t%s\n", f[1]);
    } else if (strcmp(cmd, "REPEAT") == 0) {
        if (nf < 2) { set_err(out, "BAD_ARG", "missing mode"); return; }
        if (strcmp(f[1], "off") == 0) s->repeat = TC_REPEAT_OFF;
        else if (strcmp(f[1], "one") == 0) s->repeat = TC_REPEAT_ONE;
        else if (strcmp(f[1], "all") == 0) s->repeat = TC_REPEAT_ALL;
        else { set_err(out, "BAD_ARG", "expected off|one|all"); return; }
        out->state_dirty = 1;
        snprintf(out->event, sizeof(out->event), "EV\tREPEAT\t%s\n", f[1]);
        snprintf(out->reply, sizeof(out->reply), "OK\t%s\n", f[1]);
    } else if (strcmp(cmd, "QUEUE") == 0) {
        if (nf < 2) { set_err(out, "BAD_ARG", "expected add|remove|clear|list"); return; }
        if (strcmp(f[1], "add") == 0 && nf >= 3) {
            uint64_t idx = 0;
            if (!parse_u64_strict(f[2], &idx) || idx > UINT32_MAX) {
                set_err(out, "BAD_ARG", "invalid queue index");
                return;
            }
            if (s->queue_count < TC_QUEUE_MAX) {
                s->queue[s->queue_count++] = (uint32_t)idx;
                out->state_dirty = 1;
            }
            snprintf(out->reply, sizeof(out->reply), "OK\t%u\n",
                     (unsigned int)s->queue_count);
        } else if (strcmp(f[1], "remove") == 0 && nf >= 3) {
            uint64_t pos = 0;
            if (!parse_u64_strict(f[2], &pos) || pos >= s->queue_count) {
                set_err(out, "BAD_ARG", "queue position out of range");
                return;
            }
            if (pos + 1u < s->queue_count) {
                memmove(s->queue + pos, s->queue + pos + 1u,
                        (size_t)(s->queue_count - pos - 1u) * sizeof(s->queue[0]));
            }
            s->queue_count--;
            out->state_dirty = 1;
            snprintf(out->reply, sizeof(out->reply), "OK\t%u\n",
                     (unsigned int)s->queue_count);
        } else if (strcmp(f[1], "clear") == 0) {
            s->queue_count = 0;
            out->state_dirty = 1;
            snprintf(out->reply, sizeof(out->reply), "OK\n");
        } else if (strcmp(f[1], "list") == 0) {
            size_t pos = (size_t)snprintf(out->reply, sizeof(out->reply), "OK\n");
            uint32_t i;
            for (i = 0; i < s->queue_count && pos + 32 < sizeof(out->reply); i++) {
                pos += (size_t)snprintf(out->reply + pos, sizeof(out->reply) - pos,
                                        "%u\n", (unsigned int)s->queue[i]);
            }
            snprintf(out->reply + pos, sizeof(out->reply) - pos, ".\n");
        } else {
            set_err(out, "BAD_ARG", "expected add <idx>|remove <pos>|clear|list");
        }
    } else if (strcmp(cmd, "RATE") == 0) {
        uint64_t tid = 0;
        long stars = 0;
        uint32_t i;
        if (nf == 2 && parse_u64_strict(f[1], &tid)) {
            for (i = 0; i < s->rating_count; i++)
                if (s->ratings[i].track_id == tid) stars = s->ratings[i].stars;
            snprintf(out->reply, sizeof(out->reply), "OK\t%ld\n", stars);
            return;
        }
        if (nf < 3 || !parse_u64_strict(f[1], &tid) ||
            !parse_long_strict(f[2], &stars) || stars < 1 || stars > 5) {
            set_err(out, "BAD_ARG", "expected track_id and stars 1..5");
            return;
        }
        for (i = 0; i < s->rating_count; i++) {
            if (s->ratings[i].track_id == tid) {
                s->ratings[i].stars = (uint8_t)stars;
                out->state_dirty = 1;
                snprintf(out->reply, sizeof(out->reply), "OK\n");
                return;
            }
        }
        if (s->rating_count < TC_RATINGS_MAX) {
            s->ratings[s->rating_count].track_id = tid;
            s->ratings[s->rating_count].stars = (uint8_t)stars;
            s->rating_count++;
            out->state_dirty = 1;
        } else { set_err(out, "FULL", "rating list is full"); return; }
        snprintf(out->reply, sizeof(out->reply), "OK\n");
    } else if (strcmp(cmd, "BLOCK") == 0) {
        uint8_t scope = 0, until = 0;
        uint64_t id = 0;
        if (nf < 4 || !parse_u64_strict(f[2], &id)) {
            set_err(out, "BAD_ARG", "expected scope id today|never");
            return;
        }
        if (strcmp(f[1], "track") == 0) scope = 0;
        else if (strcmp(f[1], "artist") == 0) scope = 1;
        else if (strcmp(f[1], "genre") == 0) scope = 2;
        else { set_err(out, "BAD_ARG", "expected track|artist|genre"); return; }
        if (strcmp(f[3], "today") == 0) until = 1;
        else if (strcmp(f[3], "never") == 0) until = 0;
        else { set_err(out, "BAD_ARG", "expected today|never"); return; }
        {
            int64_t expiry = 0, now = 0;
            uint32_t i;
            if (tc_wall_time_sec(&now) == TC_OK) {
                if (until && tc_next_day_sec(now, &expiry) != TC_OK) {
                    set_err(out, "IO", "cannot determine next day");
                    return;
                }
            } else if (until) {
                set_err(out, "IO", "cannot determine next day");
                return;
            }
            (void)tc_state_prune_blocks(s, now);
            for (i = 0; i < s->block_count; i++) {
                if (s->blocks[i].scope == scope && s->blocks[i].id == id) break;
            }
            if (i == TC_BLOCKS_MAX) {
                set_err(out, "FULL", "block list is full");
                return;
            }
            if (i == s->block_count) s->block_count++;
            s->blocks[i].scope = scope;
            s->blocks[i].id = id;
            s->blocks[i].expires_at = expiry;
            out->state_dirty = 1;
        }
        snprintf(out->reply, sizeof(out->reply), "OK\n");
    } else if (strcmp(cmd, "UNBLOCK") == 0) {
        uint8_t scope = 0;
        uint64_t id = 0;
        uint32_t i;
        if (nf < 3 || !parse_u64_strict(f[2], &id)) {
            set_err(out, "BAD_ARG", "expected scope id");
            return;
        }
        if (strcmp(f[1], "track") == 0) scope = 0;
        else if (strcmp(f[1], "artist") == 0) scope = 1;
        else if (strcmp(f[1], "genre") == 0) scope = 2;
        else { set_err(out, "BAD_ARG", "expected track|artist|genre"); return; }
        for (i = 0; i < s->block_count; i++) {
            if (s->blocks[i].scope == scope && s->blocks[i].id == id) {
                s->blocks[i] = s->blocks[s->block_count - 1u];
                s->block_count--;
                out->state_dirty = 1;
                break;
            }
        }
        snprintf(out->reply, sizeof(out->reply), "OK\n");
    } else if (strcmp(cmd, "MOOD") == 0) {
        if (nf == 1) {
            int64_t now = 0;
            if (tc_wall_time_sec(&now) == TC_OK && tc_state_prune_blocks(s, now))
                out->state_dirty = 1;
            snprintf(out->reply, sizeof(out->reply), "OK\t%d\t%.2f\t%.2f\n",
                     s->mood_set, (double)s->mood_energy,
                     (double)s->mood_brightness);
        } else if (nf >= 2 && strcmp(f[1], "clear") == 0) {
            s->mood_set = 0;
            out->state_dirty = 1;
            snprintf(out->reply, sizeof(out->reply), "OK\n");
        } else {
            float e = 0.0f, b = 0.0f;
            if (nf < 3 || !parse_float_strict(f[1], &e) ||
                !parse_float_strict(f[2], &b) ||
                e < -1.0f || e > 1.0f || b < -1.0f || b > 1.0f) {
                set_err(out, "BAD_ARG", "expected energy and brightness in -1..1");
                return;
            }
            s->mood_set = 1;
            (void)tc_wall_time_sec(&s->mood_at);
            s->mood_energy = e;
            s->mood_brightness = b;
            out->state_dirty = 1;
            snprintf(out->event, sizeof(out->event), "EV\tMOOD\t%.2f\t%.2f\n",
                     (double)e, (double)b);
            snprintf(out->reply, sizeof(out->reply), "OK\n");
        }
    } else if (strcmp(cmd, "LIFT") == 0) {
        if (nf < 2) { set_err(out, "BAD_ARG", "expected match|lift"); return; }
        if (strcmp(f[1], "match") == 0) s->lift_mode = 0;
        else if (strcmp(f[1], "lift") == 0) s->lift_mode = 1;
        else { set_err(out, "BAD_ARG", "expected match|lift"); return; }
        out->state_dirty = 1;
        snprintf(out->reply, sizeof(out->reply), "OK\t%s\n", f[1]);
    } else if (strcmp(cmd, "FOCUS") == 0) {
        float fv = 0.0f;
        if (nf < 2 || !parse_float_strict(f[1], &fv) || fv < 0.5f || fv > 5.0f) {
            set_err(out, "BAD_ARG", "expected focus in 0.5..5.0");
            return;
        }
        s->focus = fv;
        out->state_dirty = 1;
        snprintf(out->reply, sizeof(out->reply), "OK\t%.2f\n", (double)fv);
    } else if (strcmp(cmd, "PRIVATE") == 0) {
        if (nf < 2) { set_err(out, "BAD_ARG", "expected on|off"); return; }
        if (strcmp(f[1], "on") == 0) s->private_mode = 1;
        else if (strcmp(f[1], "off") == 0) s->private_mode = 0;
        else { set_err(out, "BAD_ARG", "expected on|off"); return; }
        out->state_dirty = 1;
        snprintf(out->event, sizeof(out->event), "EV\tPRIVATE\t%d\n",
                 s->private_mode ? 1 : 0);
        snprintf(out->reply, sizeof(out->reply), "OK\t%d\n",
                 s->private_mode ? 1 : 0);
    } else if (strcmp(cmd, "TOP") == 0) {
        /* Daemon handles TOP when a library is loaded; fallback is empty. */
        snprintf(out->reply, sizeof(out->reply), "OK\n.\n");
    } else if (strcmp(cmd, "WHY") == 0) {
        snprintf(out->reply, sizeof(out->reply),
                 "OK\nmode\t%s\nfocus\t%.2f\n.\n",
                 tc_shuffle_str(s->shuffle), (double)s->focus);
    } else if (strcmp(cmd, "RELOAD") == 0) {
        uint32_t warns = (reload_cb != NULL) ? reload_cb(reload_ud) : 0u;
        out->reload = 1;
        snprintf(out->event, sizeof(out->event), "EV\tRELOAD\t%u\n",
                 (unsigned int)warns);
        snprintf(out->reply, sizeof(out->reply), "OK\t%u\n",
                 (unsigned int)warns);
    } else if (strcmp(cmd, "QUIT") == 0) {
        out->quit = 1;
        out->state_dirty = 1;
        snprintf(out->event, sizeof(out->event), "EV\tQUIT\n");
        snprintf(out->reply, sizeof(out->reply), "OK\n");
    } else {
        set_err(out, "BAD_CMD", "unknown command");
    }
}
