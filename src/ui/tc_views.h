/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#ifndef TC_VIEWS_H
#define TC_VIEWS_H

/*
 * Pure C11 state and helpers for Stage 6 views:
 * - Time tab: 12 time blocks (6x4h x weekday/weekend), sample size,
 *   learning vs confident, top items matching TOP output.
 * - Mood tab: 2D pad (-1..1), named points, Match/Lift, 30-min mood journey,
 *   per-item override, and 2-hour mood expiry.
 * - Controls: 1..5 stars, focus slider (0.5..5.0), private mode toggle.
 */

#include "common/tc_smart.h"

#include <stdint.h>

#define TC_MOOD_EXPIRY_SEC   (2 * 3600)
#define TC_JOURNEY_DUR_SEC   (30 * 60)

typedef struct tc_time_block_view {
    int block;
    const char *label;
    uint32_t smart_n;
    uint32_t control_n;
    int confident;
    int has_data;
    uint32_t top_genre;
    uint32_t top_artist;
    uint32_t top_album;
    uint32_t top_track;
} tc_time_block_view;

typedef struct tc_mood_state_ui {
    int active;
    float energy;
    float brightness;
    int lift_mode;          /* 0=match, 1=lift */
    int64_t expires_at_sec; /* 2 hours after last explicit set */

    /* 30-minute mood journey */
    int journey_active;
    float start_e, start_b;
    float end_e, end_b;
    int64_t journey_start_sec;
    int64_t journey_end_sec;

    /* Per-item override */
    int has_override;
    uint32_t override_track_idx;
    float override_e, override_b;

    /* Ratings & controls */
    uint8_t selected_stars; /* 0=unrated, 1..5 */
    float focus;            /* 0.5..5.0 */
    int private_mode;
    int selected_block;     /* 0..11 */
} tc_mood_state_ui;

const char *tc_time_block_label(int block);
void tc_time_view_from_smart(const tc_smart_ctx *ctx, int block,
                             tc_time_block_view *out);

void tc_mood_ui_init(tc_mood_state_ui *ms);
void tc_mood_ui_set(tc_mood_state_ui *ms, float e, float b, int64_t now_sec);
void tc_mood_ui_start_journey(tc_mood_state_ui *ms, float to_e, float to_b,
                              int64_t now_sec);
void tc_mood_ui_override_track(tc_mood_state_ui *ms, uint32_t track_idx,
                               float e, float b);
void tc_mood_ui_tick(tc_mood_state_ui *ms, int64_t now_sec);
void tc_mood_ui_cycle_rating(tc_mood_state_ui *ms);
void tc_mood_ui_set_focus(tc_mood_state_ui *ms, float focus);

#endif /* TC_VIEWS_H */
