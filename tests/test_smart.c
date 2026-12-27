/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "common/tc_smart.h"
#include "platform/tc_platform.h"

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

int test_smart_all(void) {
    int failures = 0;
    tc_event ev;
    double tw = 0.0, cw = 0.0, v = 0.0;
    int b0 = 0, b1 = 0;
    double w0 = 0.0, w1 = 0.0;
    tc_smart_ctx ctx;
    tc_track_meta_lite tracks[16];
    uint32_t i;
    char why[512];

    /* 1. Evidence table tests. */
    memset(&ev, 0, sizeof(ev));
    ev.total_ms = 200000u;

    ev.source = TC_SRC_MANUAL; ev.heard_ms = 200000u; ev.end_reason = TC_END_FINISH;
    v = tc_smart_evidence(&ev, &tw, &cw);
    CHECK(fabs(v - 1.0) < 1e-6 && fabs(tw - 2.0) < 1e-6 && fabs(cw - 1.5) < 1e-6, "manual evidence");

    ev.source = TC_SRC_SMART; ev.heard_ms = 190000u; ev.end_reason = TC_END_FINISH;
    v = tc_smart_evidence(&ev, &tw, &cw);
    CHECK(fabs(v - 1.0) < 1e-6 && fabs(tw - 1.0) < 1e-6 && fabs(cw - 1.0) < 1e-6, "finish evidence");

    ev.heard_ms = 160000u; ev.end_reason = TC_END_SKIP; /* p=0.80 */
    v = tc_smart_evidence(&ev, &tw, &cw);
    CHECK(fabs(v - 1.0) < 1e-6 && fabs(tw - 0.5) < 1e-6 && fabs(cw - 0.5) < 1e-6, "late skip evidence");

    ev.heard_ms = 100000u; ev.end_reason = TC_END_SKIP; /* p=0.50 */
    v = tc_smart_evidence(&ev, &tw, &cw);
    CHECK(fabs(v - 0.5) < 1e-6 && fabs(tw - 0.25) < 1e-6 && fabs(cw - 0.5) < 1e-6, "mid skip evidence");

    ev.heard_ms = 20000u; ev.end_reason = TC_END_SKIP; /* early */
    v = tc_smart_evidence(&ev, &tw, &cw);
    CHECK(fabs(v - 0.0) < 1e-6 && fabs(tw - 0.25) < 1e-6 && fabs(cw - 1.0) < 1e-6, "early skip evidence");

    ev.source = TC_SRC_ORDER; ev.heard_ms = 190000u; ev.end_reason = TC_END_FINISH;
    v = tc_smart_evidence(&ev, &tw, &cw);
    CHECK(fabs(tw - 0.5) < 1e-6 && fabs(cw - 0.5) < 1e-6, "in-order half weight");

    ev.end_reason = TC_END_REPEAT;
    (void)tc_smart_evidence(&ev, &tw, &cw);
    CHECK(tw == 0.0 && cw == 0.0, "repeat-one counts 0");

    ev.end_reason = TC_END_PAUSE;
    (void)tc_smart_evidence(&ev, &tw, &cw);
    CHECK(tw == 0.0 && cw == 0.0, "pause counts 0");

    /* 2. Formula tests: theta, fit clamp, freshness floor, time split, mood quad. */
    CHECK(fabs(tc_smart_theta(0.0, 0.0, 0, 0, 0.6) - 0.6) < 1e-6, "theta unrated prior");
    CHECK(fabs(tc_smart_theta(0.0, 0.0, 1, 5, 0.6) - (13.0 / 15.0)) < 1e-6, "theta 5-star");
    CHECK(tc_smart_fit(100.0, 100.0, 5.0, 100.0, 1.0) <= 4.0, "fit upper clamp 4.0");
    CHECK(tc_smart_fit(0.0, 100.0, 100.0, 100.0, 1.0) >= 0.25, "fit lower clamp 0.25");
    CHECK(fabs(tc_smart_freshness(0.0) - 0.02) < 1e-6, "freshness floor 0.02");
    CHECK(tc_smart_freshness(10.0) > 0.9, "freshness rises after 10 days");

    tc_smart_time_split(1700000000, &b0, &w0, &b1, &w1);
    CHECK(b0 >= 0 && b0 < 12 && b1 >= 0 && b1 < 12, "time block bounds");
    CHECK(fabs((w0 + w1) - 1.0) < 1e-6, "time split sums to 1");
    CHECK(tc_smart_mood_quad(0, 0.5f, 0.5f) == 4, "mood not set");
    CHECK(tc_smart_mood_quad(1, 0.5f, 0.5f) == 0, "mood quad 0");
    CHECK(tc_smart_mood_quad(1, -0.5f, -0.5f) == 3, "mood quad 3");

    /* 3. Sparse cells, private mode, events.log rebuild, and WHY formatting. */
    CHECK(tc_smart_init(&ctx, 42u, 4u, 4u, 4u, 16u) == TC_OK, "smart init");
    memset(tracks, 0, sizeof(tracks));
    for (i = 0; i < 16u; i++) {
        tracks[i].genre_id = i % 4u;
        tracks[i].artist_id = i % 4u;
        tracks[i].album_id = i % 4u;
        tc_smart_set_artist_tracks(&ctx, i % 4u, 4u);
    }

    CHECK(ctx.cell_count == 0u, "sparse cells start empty");
    memset(&ev, 0, sizeof(ev));
    ev.time_sec = 1700000000;
    ev.track_idx = 3u;
    ev.source = TC_SRC_SMART;
    ev.heard_ms = 200000u;
    ev.total_ms = 200000u;
    ev.end_reason = TC_END_FINISH;

    tc_smart_record(&ctx, &ev, &tracks[3], 1); /* private mode */
    CHECK(ctx.cell_count == 0u, "private mode records nothing");

    tc_smart_record(&ctx, &ev, &tracks[3], 0);
    CHECK(ctx.cell_count == 1u, "sparse cell created only for played track");

    CHECK(tc_dir_ensure("./_tc_smart_tmp") == TC_OK, "mkdir smart tmp");
    CHECK(tc_event_log_append("./_tc_smart_tmp/events.log", &ev) == TC_OK, "append events.log");
    CHECK(tc_event_log_rebuild(&ctx, "./_tc_smart_tmp/events.log", tracks, 16u) == TC_OK,
          "rebuild from events.log");
    CHECK(ctx.cell_count == 1u, "rebuild restores sparse cell");

    (void)tc_smart_pick(&ctx, tracks, 16u, 1700000500, 1, 0.5f, 0.5f, 0, 2.0f, NULL);
    tc_smart_format_why(&ctx, why, sizeof(why));
    CHECK(strstr(why, "theta\t") != NULL && strstr(why, ".\n") != NULL, "WHY formatted");

    tc_smart_free(&ctx);
    (void)remove("./_tc_smart_tmp/events.log");
    (void)remove("./_tc_smart_tmp");
    return failures;
}
