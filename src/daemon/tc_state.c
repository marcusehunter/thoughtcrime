/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "platform/tc_platform.h"
#include "daemon/tc_state.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <math.h>

static int parse_decimal(const char *text, uint64_t *out) {
    char *end;
    unsigned long long value;
    if (!text || *text < '0' || *text > '9') return 0;
    errno = 0;
    value = strtoull(text, &end, 10);
    if (errno == ERANGE || *end != '\0') return 0;
    *out = (uint64_t)value;
    return 1;
}

static int parse_float_strict(const char *text, float *out) {
    char *end = NULL;
    double value;
    if (!text || *text == '\0') return 0;
    errno = 0;
    value = strtod(text, &end);
    if (errno == ERANGE || end == text || *end != '\0' || !isfinite(value))
        return 0;
    *out = (float)value;
    return 1;
}

int tc_state_prune_blocks(tc_player_state *s, int64_t now) {
    uint32_t i = 0;
    int changed = 0;
    if (!s || now <= 0) return 0;
    while (i < s->block_count) {
        if (s->blocks[i].expires_at && s->blocks[i].expires_at <= now) {
            s->blocks[i] = s->blocks[--s->block_count];
            changed = 1;
        } else i++;
    }
    if (s->mood_set && s->mood_at && now - s->mood_at >= TC_MOOD_SECONDS) {
        s->mood_set = 0;
        return 1;
    }
    return changed;
}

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
    fp = tc_file_open(path, "r");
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
            uint64_t vol;
            if (parse_decimal(v, &vol) && vol <= 100) s->volume = (int)vol;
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
            float f = 0.0f;
            if (parse_float_strict(v, &f) && f >= 0.5f && f <= 5.0f) s->focus = f;
        } else if (strcmp(k, "private") == 0) {
            s->private_mode = (strcmp(v, "1") == 0) ? 1 : 0;
        } else if (strcmp(k, "current_idx") == 0) {
            uint64_t index;
            if (parse_decimal(v, &index) && index <= UINT32_MAX)
                s->current_idx = (uint32_t)index;
        } else if (strcmp(k, "pos_ms") == 0) {
            uint64_t pos;
            if (parse_decimal(v, &pos)) s->pos_ms = pos;
        } else if (strcmp(k, "mood") == 0) {
            char *first = strchr(v, ','), *second;
            float e = 0.0f, b = 0.0f;
            uint64_t at;
            if (!first) continue;
            *first++ = '\0';
            second = strchr(first, ',');
            if (!second) continue;
            *second++ = '\0';
            if (parse_float_strict(v, &e) && parse_float_strict(first, &b) &&
                e >= -1.0f && e <= 1.0f && b >= -1.0f && b <= 1.0f &&
                parse_decimal(second, &at) && at <= INT64_MAX) {
                s->mood_set = 1;
                s->mood_energy = e;
                s->mood_brightness = b;
                s->mood_at = (int64_t)at;
            }
        } else if (strcmp(k, "queue") == 0 && s->queue_count < TC_QUEUE_MAX) {
            uint64_t idx;
            if (parse_decimal(v, &idx) && idx <= UINT32_MAX) {
                s->queue[s->queue_count++] = (uint32_t)idx;
            }
        } else if (strcmp(k, "rating") == 0 && s->rating_count < TC_RATINGS_MAX) {
            char *comma = strchr(v, ',');
            uint64_t id, stars;
            if (!comma) continue;
            *comma++ = '\0';
            if (parse_decimal(v, &id) && parse_decimal(comma, &stars) &&
                stars >= 1 && stars <= 5) {
                s->ratings[s->rating_count].track_id = id;
                s->ratings[s->rating_count++].stars = (uint8_t)stars;
            }
        } else if (strcmp(k, "block") == 0 && s->block_count < TC_BLOCKS_MAX) {
            char *first = strchr(v, ','), *second;
            uint64_t scope, id, expiry;
            if (!first) continue;
            *first++ = '\0';
            second = strchr(first, ',');
            if (!second) continue;
            *second++ = '\0';
            if (parse_decimal(v, &scope) && scope <= 2 &&
                parse_decimal(first, &id) && parse_decimal(second, &expiry) &&
                expiry <= INT64_MAX) {
                tc_block_entry *b = &s->blocks[s->block_count++];
                b->scope = (uint8_t)scope;
                b->id = id;
                b->expires_at = (int64_t)expiry;
            }
        }
    }
    fclose(fp);
    {
        int64_t now = 0;
        if (tc_wall_time_sec(&now) == TC_OK) (void)tc_state_prune_blocks(s, now);
    }
    return TC_OK;
}

tc_status tc_state_save_atomic(const tc_player_state *s, const char *path) {
    char tmp[4096];
    FILE *fp;
    int written, flushed, closed;
    uint32_t i;
    if (s == NULL || path == NULL || path[0] == '\0') return TC_ERR_INVALID;
    if (snprintf(tmp, sizeof(tmp), "%s.tmp", path) >= (int)sizeof(tmp)) {
        return TC_ERR_OVERFLOW;
    }
    fp = tc_file_open(tmp, "w");
    if (fp == NULL) return TC_ERR_IO;
    written = fprintf(fp,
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
                (unsigned long long)s->pos_ms);
    if (written >= 0 && s->mood_set) {
        written = fprintf(fp, "mood=%.4f,%.4f,%lld\n",
                          (double)s->mood_energy,
                          (double)s->mood_brightness,
                          (long long)s->mood_at);
    }
    for (i = 0; written >= 0 && i < s->queue_count && i < TC_QUEUE_MAX; i++)
        written = fprintf(fp, "queue=%u\n", (unsigned int)s->queue[i]);
    for (i = 0; written >= 0 && i < s->rating_count && i < TC_RATINGS_MAX; i++)
        written = fprintf(fp, "rating=%llu,%u\n",
                          (unsigned long long)s->ratings[i].track_id,
                          (unsigned int)s->ratings[i].stars);
    for (i = 0; written >= 0 && i < s->block_count && i < TC_BLOCKS_MAX; i++)
        written = fprintf(fp, "block=%u,%llu,%lld\n",
                          (unsigned int)s->blocks[i].scope,
                          (unsigned long long)s->blocks[i].id,
                          (long long)s->blocks[i].expires_at);
    flushed = fflush(fp);
    closed = fclose(fp);
    if (written < 0 || flushed != 0 || closed != 0) {
        (void)tc_file_remove(tmp);
        return TC_ERR_IO;
    }
    return tc_file_replace_atomic(tmp, path);
}
