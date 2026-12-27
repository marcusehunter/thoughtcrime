/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "daemon/tc_state.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void tc_state_defaults(tc_player_state *s) {
    if (s == NULL) return;
    memset(s, 0, sizeof(*s));
    s->play_state = TC_PLAY_STOPPED;
    s->volume = 80;
    s->shuffle = TC_SHUFFLE_SMART;
    s->repeat = TC_REPEAT_OFF;
    s->lift_mode = 0;
    s->focus = 2.0f;
}

const char *tc_play_state_str(tc_play_state ps) {
    switch (ps) {
    case TC_PLAY_PLAYING: return "playing";
    case TC_PLAY_PAUSED:  return "paused";
    default:              return "stopped";
    }
}

const char *tc_shuffle_str(tc_shuffle_mode m) {
    switch (m) {
    case TC_SHUFFLE_OFF:   return "off";
    case TC_SHUFFLE_ALBUM: return "album";
    case TC_SHUFFLE_PLAIN: return "plain";
    default:               return "smart";
    }
}

const char *tc_repeat_str(tc_repeat_mode m) {
    switch (m) {
    case TC_REPEAT_ONE: return "one";
    case TC_REPEAT_ALL: return "all";
    default:            return "off";
    }
}

tc_status tc_state_load(tc_player_state *s, const char *path) {
    FILE *fp;
    char line[256];
    if (s == NULL || path == NULL) return TC_ERR_INVALID;
    fp = fopen(path, "r");
    if (fp == NULL) return TC_OK; /* missing state uses defaults */

    while (fgets(line, sizeof(line), fp) != NULL) {
        char *eq = strchr(line, '=');
        char *k, *v;
        size_t vlen;
        if (eq == NULL) continue;
        *eq = '\0';
        k = line;
        v = eq + 1;
        vlen = strlen(v);
        while (vlen > 0 && (v[vlen - 1] == '\n' || v[vlen - 1] == '\r')) {
            v[--vlen] = '\0';
        }
        if (strcmp(k, "volume") == 0) {
            int vol = atoi(v);
            if (vol >= 0 && vol <= 100) s->volume = vol;
        } else if (strcmp(k, "shuffle") == 0) {
            if (strcmp(v, "off") == 0) s->shuffle = TC_SHUFFLE_OFF;
            else if (strcmp(v, "album") == 0) s->shuffle = TC_SHUFFLE_ALBUM;
            else if (strcmp(v, "plain") == 0) s->shuffle = TC_SHUFFLE_PLAIN;
            else if (strcmp(v, "smart") == 0) s->shuffle = TC_SHUFFLE_SMART;
        } else if (strcmp(k, "repeat") == 0) {
            if (strcmp(v, "off") == 0) s->repeat = TC_REPEAT_OFF;
            else if (strcmp(v, "one") == 0) s->repeat = TC_REPEAT_ONE;
            else if (strcmp(v, "all") == 0) s->repeat = TC_REPEAT_ALL;
        } else if (strcmp(k, "lift") == 0) {
            s->lift_mode = (strcmp(v, "lift") == 0) ? 1 : 0;
        } else if (strcmp(k, "focus") == 0) {
            float f = (float)strtod(v, NULL);
            if (f >= 0.5f && f <= 5.0f) s->focus = f;
        } else if (strcmp(k, "private") == 0) {
            s->private_mode = (strcmp(v, "1") == 0) ? 1 : 0;
        } else if (strcmp(k, "current_idx") == 0) {
            s->current_idx = (uint32_t)strtoul(v, NULL, 10);
        } else if (strcmp(k, "pos_ms") == 0) {
            s->pos_ms = (uint64_t)strtoull(v, NULL, 10);
        }
    }
    fclose(fp);
    return TC_OK;
}

tc_status tc_state_save_atomic(const tc_player_state *s, const char *path) {
    char tmp[4096];
    FILE *fp;
    if (s == NULL || path == NULL || path[0] == '\0') return TC_ERR_INVALID;
    if (snprintf(tmp, sizeof(tmp), "%s.tmp", path) >= (int)sizeof(tmp)) {
        return TC_ERR_OVERFLOW;
    }
    fp = fopen(tmp, "w");
    if (fp == NULL) return TC_ERR_IO;
    if (fprintf(fp,
                "volume=%d\n"
                "shuffle=%s\n"
                "repeat=%s\n"
                "lift=%s\n"
                "focus=%.2f\n"
                "private=%d\n"
                "current_idx=%u\n"
                "pos_ms=%llu\n",
                s->volume,
                tc_shuffle_str(s->shuffle),
                tc_repeat_str(s->repeat),
                s->lift_mode ? "lift" : "match",
                (double)s->focus,
                s->private_mode ? 1 : 0,
                (unsigned int)s->current_idx,
                (unsigned long long)s->pos_ms) < 0 ||
        fflush(fp) != 0 || fclose(fp) != 0) {
        (void)remove(tmp);
        return TC_ERR_IO;
    }
    return tc_file_replace_atomic(tmp, path);
}
