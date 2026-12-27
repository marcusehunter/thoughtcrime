/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "ui/tc_views.h"

#include <stdio.h>
#include <string.h>

static float clampf(float x, float lo, float hi) {
    if (x < lo) return lo;
    if (x > hi) return hi;
    return x;
}

const char *tc_time_block_label(int block) {
    static const char *labels[TC_TIME_BLOCKS] = {
        "Wkdy 04-08", "Wkdy 08-12", "Wkdy 12-16",
        "Wkdy 16-20", "Wkdy 20-00", "Wkdy 00-04",
        "Wknd 04-08", "Wknd 08-12", "Wknd 12-16",
        "Wknd 16-20", "Wknd 20-00", "Wknd 00-04"
    };
    if (block < 0 || block >= TC_TIME_BLOCKS) return "Unknown";
    return labels[block];
}

void tc_time_view_from_smart(const tc_smart_ctx *ctx, int block,
                             tc_time_block_view *out) {
    char top_buf[512];
    char *p;

    if (out == NULL) return;
    memset(out, 0, sizeof(*out));
    out->block = block;
    out->label = tc_time_block_label(block);
    if (ctx == NULL || block < 0 || block >= TC_TIME_BLOCKS) return;

    tc_smart_format_top(ctx, block, top_buf, sizeof(top_buf));
    out->smart_n = ctx->block_conf[block].smart_n;
    out->control_n = ctx->block_conf[block].control_n;
    out->confident = ctx->block_conf[block].confident;
    out->has_data = (strstr(top_buf, "empty\t") == NULL);

    if ((p = strstr(top_buf, "genre\t")) != NULL) {
        (void)sscanf(p, "genre\t%u", &out->top_genre);
    }
    if ((p = strstr(top_buf, "artist\t")) != NULL) {
        (void)sscanf(p, "artist\t%u", &out->top_artist);
    }
    if ((p = strstr(top_buf, "album\t")) != NULL) {
        (void)sscanf(p, "album\t%u", &out->top_album);
    }
    if ((p = strstr(top_buf, "track\t")) != NULL) {
        (void)sscanf(p, "track\t%u", &out->top_track);
    }
}

void tc_mood_ui_init(tc_mood_state_ui *ms) {
    if (ms == NULL) return;
    memset(ms, 0, sizeof(*ms));
    ms->focus = 2.0f;
}

void tc_mood_ui_set(tc_mood_state_ui *ms, float e, float b, int64_t now_sec) {
    if (ms == NULL) return;
    ms->active = 1;
    ms->energy = clampf(e, -1.0f, 1.0f);
    ms->brightness = clampf(b, -1.0f, 1.0f);
    ms->expires_at_sec = now_sec + (int64_t)TC_MOOD_EXPIRY_SEC;
    ms->journey_active = 0;
}

void tc_mood_ui_start_journey(tc_mood_state_ui *ms, float to_e, float to_b,
                              int64_t now_sec) {
    if (ms == NULL) return;
    ms->active = 1;
    ms->journey_active = 1;
    ms->start_e = ms->energy;
    ms->start_b = ms->brightness;
    ms->end_e = clampf(to_e, -1.0f, 1.0f);
    ms->end_b = clampf(to_b, -1.0f, 1.0f);
    ms->journey_start_sec = now_sec;
    ms->journey_end_sec = now_sec + (int64_t)TC_JOURNEY_DUR_SEC;
    ms->expires_at_sec = now_sec + (int64_t)TC_MOOD_EXPIRY_SEC;
}

void tc_mood_ui_override_track(tc_mood_state_ui *ms, uint32_t track_idx,
                               float e, float b) {
    if (ms == NULL) return;
    ms->has_override = 1;
    ms->override_track_idx = track_idx;
    ms->override_e = clampf(e, -1.0f, 1.0f);
    ms->override_b = clampf(b, -1.0f, 1.0f);
}

void tc_mood_ui_tick(tc_mood_state_ui *ms, int64_t now_sec) {
    if (ms == NULL) return;
    if (ms->journey_active) {
        if (now_sec >= ms->journey_end_sec) {
            ms->energy = ms->end_e;
            ms->brightness = ms->end_b;
            ms->journey_active = 0;
        } else if (now_sec > ms->journey_start_sec) {
            float t = (float)(now_sec - ms->journey_start_sec) /
                      (float)(ms->journey_end_sec - ms->journey_start_sec);
            ms->energy = ms->start_e + (ms->end_e - ms->start_e) * t;
            ms->brightness = ms->start_b + (ms->end_b - ms->start_b) * t;
        }
    }
    if (ms->active && now_sec >= ms->expires_at_sec) {
        ms->active = 0;
        ms->journey_active = 0;
        ms->energy = 0.0f;
        ms->brightness = 0.0f;
    }
}

void tc_mood_ui_cycle_rating(tc_mood_state_ui *ms) {
    if (ms == NULL) return;
    ms->selected_stars = (uint8_t)((ms->selected_stars % 5u) + 1u);
}

void tc_mood_ui_set_focus(tc_mood_state_ui *ms, float focus) {
    if (ms == NULL) return;
    ms->focus = clampf(focus, 0.5f, 5.0f);
}
