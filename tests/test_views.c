/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "common/tc_smart.h"
#include "ui/tc_views.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define CHECK(cond, msg)                                                 \
    do {                                                                 \
        if (!(cond)) {                                                   \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, msg);\
            failures++;                                                  \
        }                                                                \
    } while (0)

int test_views_all(void) {
    int failures = 0;
    tc_smart_ctx ctx;
    tc_time_block_view tv;
    tc_mood_state_ui ms;
    char top_buf[512];
    tc_track_meta_lite tr;
    tc_event ev;

    /* 1. Empty history reads well and matches TOP output. */
    CHECK(tc_smart_init(&ctx, 1u, 4u, 4u, 4u, 4u) == TC_OK, "smart init");
    tc_smart_format_top(&ctx, 0, top_buf, sizeof(top_buf));
    CHECK(strstr(top_buf, "status\tlearning") != NULL, "TOP empty status learning");
    CHECK(strstr(top_buf, "empty\tNo listening history yet") != NULL, "TOP empty copy");

    tc_time_view_from_smart(&ctx, 0, &tv);
    CHECK(tv.has_data == 0 && tv.confident == 0 && tv.smart_n == 0u,
          "Time view matches empty TOP");
    CHECK(strcmp(tv.label, "Wkdy 04-08") == 0, "block 0 label");

    /* 2. With one event, Time view top_track matches TOP output. */
    memset(&tr, 0, sizeof(tr));
    tr.genre_id = 2u; tr.artist_id = 1u; tr.album_id = 3u;
    memset(&ev, 0, sizeof(ev));
    ev.time_sec = 1700000000;
    ev.track_idx = 2u;
    ev.source = TC_SRC_SMART;
    ev.heard_ms = 200000u; ev.total_ms = 200000u;
    ev.end_reason = TC_END_FINISH;
    tc_smart_record(&ctx, &ev, &tr, 0);
    {
        int b0 = 0;
        tc_smart_time_split(ev.time_sec, &b0, NULL, NULL, NULL);
        tc_smart_format_top(&ctx, b0, top_buf, sizeof(top_buf));
        tc_time_view_from_smart(&ctx, b0, &tv);
        CHECK(tv.has_data == 1 && tv.top_track == 2u &&
              strstr(top_buf, "track\t2\n") != NULL,
              "Time view matches TOP top_track");
        CHECK(tv.top_genre == 2u && tv.top_artist == 1u && tv.top_album == 3u,
              "Time view matches TOP genre/artist/album");
    }
    tc_smart_free(&ctx);

    /* 3. Mood pad, 30-min journey, 2-hour expiry, override, stars, focus. */
    tc_mood_ui_init(&ms);
    tc_mood_ui_set(&ms, -0.6f, -0.4f, 1000);
    CHECK(ms.active == 1 && fabsf(ms.energy + 0.6f) < 1e-4f, "mood set");

    tc_mood_ui_start_journey(&ms, 0.6f, 0.8f, 1000);
    tc_mood_ui_tick(&ms, 1000 + TC_JOURNEY_DUR_SEC / 2);
    CHECK(fabsf(ms.energy - 0.0f) < 0.01f && fabsf(ms.brightness - 0.2f) < 0.01f,
          "journey midpoint interpolated");

    tc_mood_ui_tick(&ms, 1000 + TC_JOURNEY_DUR_SEC);
    CHECK(ms.journey_active == 0 && fabsf(ms.energy - 0.6f) < 1e-4f,
          "journey finished at target");

    tc_mood_ui_tick(&ms, 1000 + TC_MOOD_EXPIRY_SEC);
    CHECK(ms.active == 0 && ms.energy == 0.0f && ms.brightness == 0.0f,
          "mood expires after 2 hours");

    tc_mood_ui_override_track(&ms, 7u, 0.9f, -0.2f);
    CHECK(ms.has_override == 1 && ms.override_track_idx == 7u, "track override");

    tc_mood_ui_cycle_rating(&ms);
    CHECK(ms.selected_stars == 1u, "Y cycles rating 0 -> 1");
    tc_mood_ui_set_focus(&ms, 99.0f);
    CHECK(ms.focus == 5.0f, "focus clamped to 5.0");

    return failures;
}
