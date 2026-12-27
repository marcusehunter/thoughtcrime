/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
/*
 * Thoughtcrime smart shuffle simulator (Stage 4).
 * - Tests 20 seeds where listener taste varies by time block and mood.
 * - Verifies smart picks are skipped less than control picks.
 * - Verifies a sudden taste flip is relearned.
 * - Reports false-confidence rate on a listener with no preferences.
 * - Times one smart pick from 50,000 tracks.
 */
#include "common/tc_smart.h"
#include "platform/tc_platform.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static double sim_rng(uint64_t *s) {
    uint64_t x = *s;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    *s = x;
    return (double)((x * UINT64_C(2685821657736338717)) >> 11) *
           (1.0 / 9007199254740992.0);
}

int main(void) {
    const uint32_t n_tracks = 200u;
    const uint32_t n_genres = 4u;
    tc_track_meta_lite *tracks = (tc_track_meta_lite *)calloc(
        n_tracks, sizeof(tc_track_meta_lite));
    uint32_t i, seed;
    int smart_wins = 0;
    int false_conf = 0;
    double tot_smart_skip = 0.0, tot_ctrl_skip = 0.0;
    double relearn_before = 0.0, relearn_after = 0.0;

    if (tracks == NULL) return 1;
    for (i = 0; i < n_tracks; i++) {
        tracks[i].genre_id = i % n_genres;
        tracks[i].artist_id = i % 20u;
        tracks[i].album_id = i % 40u;
        tracks[i].mood_e = (tracks[i].genre_id == 0) ? 0.7f : -0.5f;
        tracks[i].mood_b = (tracks[i].genre_id == 0) ? 0.6f : -0.4f;
    }

    /* 1. 20 seeds: time/mood-dependent listener. */
    for (seed = 1u; seed <= 20u; seed++) {
        tc_smart_ctx ctx;
        uint64_t rng = UINT64_C(0x99887766) * (uint64_t)seed;
        uint32_t smart_n = 0, smart_skips = 0, ctrl_n = 0, ctrl_skips = 0;
        uint32_t step;
        int64_t t = 1700000000;

        (void)tc_smart_init(&ctx, seed * 101u, n_genres, 20u, 40u, n_tracks);
        for (i = 0; i < 20u; i++) tc_smart_set_artist_tracks(&ctx, i, 10u);

        for (step = 0; step < 1000u; step++) {
            int is_ctrl = 0;
            int morning = ((step / 10u) % 2u) == 0u;
            int64_t ts = t + (int64_t)(morning ? 8 : 22) * 3600 + (int64_t)step * 180;
            float me = morning ? 0.7f : -0.5f;
            float mb = morning ? 0.6f : -0.4f;
            uint32_t idx = tc_smart_pick(&ctx, tracks, n_tracks, ts,
                                         1, me, mb, 0, 2.0f, &is_ctrl);
            uint32_t fav_genre = morning ? 0u : 2u;
            double p_skip = (tracks[idx].genre_id == fav_genre) ? 0.10 : 0.70;
            int skipped = (sim_rng(&rng) < p_skip);
            tc_event ev;
            memset(&ev, 0, sizeof(ev));
            ev.time_sec = ts;
            ev.track_idx = idx;
            ev.source = is_ctrl ? TC_SRC_CONTROL : TC_SRC_SMART;
            ev.total_ms = 200000u;
            ev.heard_ms = skipped ? 15000u : 195000u;
            ev.end_reason = skipped ? TC_END_SKIP : TC_END_FINISH;
            ev.mood_set = 1;
            ev.mood_e = me;
            ev.mood_b = mb;
            tc_smart_record(&ctx, &ev, &tracks[idx], 0);
            if (step >= 200u) {
                if (is_ctrl) { ctrl_n++; if (skipped) ctrl_skips++; }
                else { smart_n++; if (skipped) smart_skips++; }
            }
        }
        {
            double rs = smart_n ? (double)smart_skips / (double)smart_n : 0.0;
            double rc = ctrl_n ? (double)ctrl_skips / (double)ctrl_n : 0.0;
            tot_smart_skip += rs;
            tot_ctrl_skip += rc;
            if (rs < rc) smart_wins++;
        }
        tc_smart_free(&ctx);
    }

    printf("20 seeds: smart skip rate = %.3f, control skip rate = %.3f, smart wins = %d/20\n",
           tot_smart_skip / 20.0, tot_ctrl_skip / 20.0, smart_wins);

    /* 2. Taste flip relearning test (genre 0 -> genre 1). */
    {
        tc_smart_ctx ctx;
        uint64_t rng = UINT64_C(0xCAFEBABE);
        uint32_t step, s1 = 0, n1 = 0, s2 = 0, n2 = 0;
        int64_t t = 1700000000;
        (void)tc_smart_init(&ctx, 777u, n_genres, 20u, 40u, n_tracks);
        for (step = 0; step < 1200u; step++) {
            int is_ctrl = 0;
            int64_t ts = t + (int64_t)step * 600;
            uint32_t fav = (step < 600u) ? 0u : 1u;
            uint32_t idx = tc_smart_pick(&ctx, tracks, n_tracks, ts, 0, 0, 0, 0, 2.0f, &is_ctrl);
            double p_skip = (tracks[idx].genre_id == fav) ? 0.1 : 0.75;
            int skipped = (sim_rng(&rng) < p_skip);
            tc_event ev;
            memset(&ev, 0, sizeof(ev));
            ev.time_sec = ts;
            ev.track_idx = idx;
            ev.source = is_ctrl ? TC_SRC_CONTROL : TC_SRC_SMART;
            ev.total_ms = 200000u;
            ev.heard_ms = skipped ? 15000u : 195000u;
            ev.end_reason = skipped ? TC_END_SKIP : TC_END_FINISH;
            tc_smart_record(&ctx, &ev, &tracks[idx], 0);
            if (!is_ctrl && step >= 600u && step < 750u) { n1++; if (skipped) s1++; }
            if (!is_ctrl && step >= 1000u) { n2++; if (skipped) s2++; }
        }
        relearn_before = n1 ? (double)s1 / (double)n1 : 0.0;
        relearn_after = n2 ? (double)s2 / (double)n2 : 0.0;
        printf("taste flip: skip rate after flip = %.3f -> relearned = %.3f\n",
               relearn_before, relearn_after);
        tc_smart_free(&ctx);
    }

    /* 3. False-confidence rate on a listener with NO preferences (20 seeds). */
    for (seed = 1u; seed <= 20u; seed++) {
        tc_smart_ctx ctx;
        uint64_t rng = UINT64_C(0x55AA1122) * (uint64_t)seed;
        uint32_t step;
        int64_t t = 1700000000;
        int any_conf = 0;
        int b;
        (void)tc_smart_init(&ctx, seed * 313u, n_genres, 20u, 40u, n_tracks);
        for (step = 0; step < 500u; step++) {
            int is_ctrl = 0;
            int64_t ts = t + (int64_t)step * 300;
            uint32_t idx = tc_smart_pick(&ctx, tracks, n_tracks, ts, 0, 0, 0, 0, 2.0f, &is_ctrl);
            int skipped = (sim_rng(&rng) < 0.35); /* uniform, no preference */
            tc_event ev;
            memset(&ev, 0, sizeof(ev));
            ev.time_sec = ts;
            ev.track_idx = idx;
            ev.source = is_ctrl ? TC_SRC_CONTROL : TC_SRC_SMART;
            ev.total_ms = 200000u;
            ev.heard_ms = skipped ? 15000u : 195000u;
            ev.end_reason = skipped ? TC_END_SKIP : TC_END_FINISH;
            tc_smart_record(&ctx, &ev, &tracks[idx], 0);
        }
        for (b = 0; b < TC_TIME_BLOCKS; b++) {
            if (tc_smart_block_confident(&ctx, b)) any_conf = 1;
        }
        if (any_conf) false_conf++;
        tc_smart_free(&ctx);
    }
    printf("no-preference false confidence: %d/20 seeds (%.1f%%)\n",
           false_conf, (double)false_conf * 5.0);

    free(tracks);

    /* 4. Time one pick from 50,000 tracks. */
    {
        const uint32_t n50k = 50000u;
        tc_track_meta_lite *big = (tc_track_meta_lite *)calloc(
            n50k, sizeof(tc_track_meta_lite));
        tc_smart_ctx ctx;
        uint64_t t0 = 0, t1 = 0;
        if (big != NULL && tc_smart_init(&ctx, 12345u, 20u, 500u, 2000u, n50k) == TC_OK) {
            for (i = 0; i < n50k; i++) {
                big[i].genre_id = i % 20u;
                big[i].artist_id = i % 500u;
                big[i].album_id = i % 2000u;
            }
            (void)tc_monotonic_ns(&t0);
            (void)tc_smart_pick(&ctx, big, n50k, 1700000000, 1, 0.2f, 0.3f, 0, 2.0f, NULL);
            (void)tc_monotonic_ns(&t1);
            printf("50,000-track single pick: %.3f ms\n",
                   (double)(t1 - t0) / 1000000.0);
            tc_smart_free(&ctx);
        }
        free(big);
    }

    return (smart_wins == 20 && relearn_after < relearn_before) ? 0 : 1;
}
