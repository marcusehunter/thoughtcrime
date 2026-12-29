/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "platform/tc_platform.h"
#include "common/tc_smart.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static double clampd(double x, double lo, double hi) {
    if (x < lo) return lo;
    if (x > hi) return hi;
    return x;
}

static float clampf(float x, float lo, float hi) {
    if (x < lo) return lo;
    if (x > hi) return hi;
    return x;
}

/* xorshift64* PRNG returning uniform double in [0, 1). */
static double rng_unit(uint64_t *state) {
    uint64_t x = *state;
    if (x == 0) x = UINT64_C(0x9E3779B97F4A7C15);
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    *state = x;
    return (double)((x * UINT64_C(2685821657736338717)) >> 11) *
           (1.0 / 9007199254740992.0);
}

static tc_track_cell *cell_find(const tc_smart_ctx *ctx, uint32_t track_idx) {
    uint32_t slot;
    if (ctx == NULL || track_idx >= ctx->cell_index_cap) return NULL;
    slot = ctx->cell_index[track_idx];
    if (slot == 0) return NULL;
    return &ctx->cells[slot - 1u];
}

static tc_track_cell *cell_get_or_create(tc_smart_ctx *ctx, uint32_t track_idx) {
    tc_track_cell *c = cell_find(ctx, track_idx);
    if (c != NULL) return c;
    if (track_idx >= ctx->cell_index_cap) return NULL;
    if (ctx->cell_count == ctx->cell_cap) {
        uint32_t new_cap = (ctx->cell_cap == 0) ? 32u : ctx->cell_cap * 2u;
        tc_track_cell *next = (tc_track_cell *)realloc(
            ctx->cells, (size_t)new_cap * sizeof(tc_track_cell));
        if (next == NULL) return NULL;
        ctx->cells = next;
        ctx->cell_cap = new_cap;
    }
    c = &ctx->cells[ctx->cell_count++];
    memset(c, 0, sizeof(*c));
    c->track_idx = track_idx;
    ctx->cell_index[track_idx] = ctx->cell_count;
    return c;
}

tc_status tc_smart_init(tc_smart_ctx *ctx, uint64_t seed,
                        uint32_t genres, uint32_t artists,
                        uint32_t albums, uint32_t tracks) {
    if (ctx == NULL) return TC_ERR_INVALID;
    memset(ctx, 0, sizeof(*ctx));
    ctx->rng_state = seed ? seed : UINT64_C(0x123456789ABCDEF);
    ctx->genre_count = genres ? genres : 1u;
    ctx->artist_count = artists ? artists : 1u;
    ctx->album_count = albums ? albums : 1u;
    ctx->track_count = tracks;

    ctx->genres = (tc_sn *)calloc(ctx->genre_count, sizeof(tc_sn));
    ctx->artists = (tc_sn *)calloc(ctx->artist_count, sizeof(tc_sn));
    ctx->albums = (tc_sn *)calloc(ctx->album_count, sizeof(tc_sn));
    ctx->genre_time = (tc_sn *)calloc((size_t)ctx->genre_count * TC_TIME_BLOCKS, sizeof(tc_sn));
    ctx->artist_time = (tc_sn *)calloc((size_t)ctx->artist_count * TC_TIME_BLOCKS, sizeof(tc_sn));
    ctx->album_time = (tc_sn *)calloc((size_t)ctx->album_count * TC_TIME_BLOCKS, sizeof(tc_sn));
    ctx->genre_mood = (tc_sn *)calloc((size_t)ctx->genre_count * TC_MOOD_QUADS, sizeof(tc_sn));
    ctx->artist_mood = (tc_sn *)calloc((size_t)ctx->artist_count * TC_MOOD_QUADS, sizeof(tc_sn));
    ctx->album_mood = (tc_sn *)calloc((size_t)ctx->album_count * TC_MOOD_QUADS, sizeof(tc_sn));
    ctx->artist_tracks = (uint32_t *)calloc(ctx->artist_count, sizeof(uint32_t));
    ctx->cell_index_cap = tracks;
    if (tracks > 0) {
        ctx->cell_index = (uint32_t *)calloc(tracks, sizeof(uint32_t));
    }

    if (!ctx->genres || !ctx->artists || !ctx->albums ||
        !ctx->genre_time || !ctx->artist_time || !ctx->album_time ||
        !ctx->genre_mood || !ctx->artist_mood || !ctx->album_mood ||
        !ctx->artist_tracks || (tracks > 0 && !ctx->cell_index)) {
        tc_smart_free(ctx);
        return TC_ERR_NO_MEMORY;
    }
    return TC_OK;
}

void tc_smart_free(tc_smart_ctx *ctx) {
    if (ctx == NULL) return;
    free(ctx->genres);
    free(ctx->artists);
    free(ctx->albums);
    free(ctx->genre_time);
    free(ctx->artist_time);
    free(ctx->album_time);
    free(ctx->genre_mood);
    free(ctx->artist_mood);
    free(ctx->album_mood);
    free(ctx->artist_tracks);
    free(ctx->cells);
    free(ctx->cell_index);
    memset(ctx, 0, sizeof(*ctx));
}

void tc_smart_reset(tc_smart_ctx *ctx) {
    if (ctx == NULL) return;
    memset(ctx->genres, 0, ctx->genre_count * sizeof(tc_sn));
    memset(ctx->artists, 0, ctx->artist_count * sizeof(tc_sn));
    memset(ctx->albums, 0, ctx->album_count * sizeof(tc_sn));
    memset(ctx->genre_time, 0, (size_t)ctx->genre_count * TC_TIME_BLOCKS * sizeof(tc_sn));
    memset(ctx->artist_time, 0, (size_t)ctx->artist_count * TC_TIME_BLOCKS * sizeof(tc_sn));
    memset(ctx->album_time, 0, (size_t)ctx->album_count * TC_TIME_BLOCKS * sizeof(tc_sn));
    memset(ctx->genre_mood, 0, (size_t)ctx->genre_count * TC_MOOD_QUADS * sizeof(tc_sn));
    memset(ctx->artist_mood, 0, (size_t)ctx->artist_count * TC_MOOD_QUADS * sizeof(tc_sn));
    memset(ctx->album_mood, 0, (size_t)ctx->album_count * TC_MOOD_QUADS * sizeof(tc_sn));
    if (ctx->cell_index && ctx->cell_index_cap > 0) {
        memset(ctx->cell_index, 0, ctx->cell_index_cap * sizeof(uint32_t));
    }
    ctx->cell_count = 0;
    ctx->recent_count = 0;
    ctx->recent_artist_count = 0;
    ctx->vibe_e = 0.0f;
    ctx->vibe_b = 0.0f;
    ctx->last_decay_sec = 0;
    memset(ctx->block_conf, 0, sizeof(ctx->block_conf));
}

void tc_smart_set_artist_tracks(tc_smart_ctx *ctx, uint32_t artist_id,
                                uint32_t count) {
    if (ctx != NULL && artist_id < ctx->artist_count) {
        ctx->artist_tracks[artist_id] = count;
    }
}

/* --- Pure formulas matching docs/SPEC.md --- */

double tc_smart_evidence(const tc_event *ev, double *out_taste_w,
                         double *out_ctx_w) {
    double val = 0.0, tw = 0.0, cw = 0.0;
    double p = 0.0;

    if (out_taste_w) *out_taste_w = 0.0;
    if (out_ctx_w) *out_ctx_w = 0.0;
    if (ev == NULL) return 0.0;

    /* Pause, quit, error, unplug, and repeat-one count nothing. */
    if (ev->end_reason == TC_END_PAUSE || ev->end_reason == TC_END_QUIT ||
        ev->end_reason == TC_END_ERROR || ev->end_reason == TC_END_UNPLUG ||
        ev->end_reason == TC_END_REPEAT) {
        return 0.0;
    }

    if (ev->total_ms > 0) {
        p = clampd((double)ev->heard_ms / (double)ev->total_ms, 0.0, 1.0);
    }

    if (ev->source == TC_SRC_MANUAL) {
        val = 1.0; tw = 2.0; cw = 1.5;
    } else if (ev->end_reason == TC_END_FINISH || p >= 0.9) {
        val = 1.0; tw = 1.0; cw = 1.0;
    } else if (p >= 0.75) {
        val = 1.0; tw = 0.5; cw = 0.5;
    } else if (p < 0.25 || (ev->heard_ms < 30000u && p < 0.5)) {
        val = 0.0; tw = 0.25; cw = 1.0;
    } else {
        val = p; tw = 0.25; cw = 0.5;
    }

    /* In-order album play counts at half weight. */
    if (ev->source == TC_SRC_ORDER) {
        tw *= 0.5;
        cw *= 0.5;
    }

    if (out_taste_w) *out_taste_w = tw;
    if (out_ctx_w) *out_ctx_w = cw;
    return val;
}

double tc_smart_theta(double s, double n, int rated, uint8_t stars,
                      double parent_theta) {
    if (rated && stars >= 1 && stars <= 5) {
        double r = (double)(stars - 1u) / 4.0;
        return (s + 10.0 * r + 5.0 * parent_theta) / (n + 10.0 + 5.0);
    }
    return (s + 5.0 * parent_theta) / (n + 5.0);
}

double tc_smart_fit(double cell_s, double cell_n, double node_s, double node_n,
                    double parent_fit) {
    double usual = (node_n > 0.0) ? (node_s / node_n) : TC_GLOBAL_PRIOR;
    double raw_rate;
    double fit;
    if (usual < 0.05) usual = 0.05;
    raw_rate = (cell_n > 0.0) ? (cell_s / cell_n) : usual;
    fit = (cell_n * (raw_rate / usual) + 8.0 * parent_fit) / (cell_n + 8.0);
    return clampd(fit, 0.25, 4.0);
}

double tc_smart_freshness(double days_since_played) {
    double f;
    if (days_since_played <= 0.0) return 0.02;
    f = 1.0 - exp(-days_since_played / 3.0);
    return (f < 0.02) ? 0.02 : f;
}

void tc_smart_time_split(int64_t unix_sec, int *b0, double *w0,
                         int *b1, double *w1) {
    /* Pure UTC calendar arithmetic (day starts at 04:00; 1970-01-01 was Thursday=3). */
    int64_t adj = unix_sec - 4 * 3600;
    int64_t days = adj / 86400;
    int64_t sec_in_day = adj % 86400;
    int dow, weekend, idx0, idx1;
    double hour, pos, frac;

    if (sec_in_day < 0) {
        sec_in_day += 86400;
        days -= 1;
    }
    dow = (int)((days + 3) % 7);
    if (dow < 0) dow += 7;
    weekend = (dow >= 5) ? 1 : 0; /* Sat/Sun */

    hour = (double)sec_in_day / 3600.0; /* 0..24 relative to 04:00 */
    pos = hour / 4.0 - 0.5;             /* centered on 0..5 */
    if (pos < 0.0) pos += 6.0;
    idx0 = ((int)floor(pos)) % 6;
    idx1 = (idx0 + 1) % 6;
    frac = pos - floor(pos);

    if (b0) *b0 = weekend * 6 + idx0;
    if (w0) *w0 = 1.0 - frac;
    if (b1) *b1 = weekend * 6 + idx1;
    if (w1) *w1 = frac;
}

int tc_smart_mood_quad(int mood_set, float e, float b) {
    if (!mood_set) return 4;
    if (e >= 0.0f && b >= 0.0f) return 0; /* high energy, bright */
    if (e >= 0.0f && b < 0.0f)  return 1; /* high energy, dark */
    if (e < 0.0f && b >= 0.0f)  return 2; /* low energy, bright */
    return 3;                              /* low energy, dark */
}

static void decay_array(tc_sn *arr, size_t n, double factor) {
    size_t i;
    for (i = 0; i < n; i++) {
        arr[i].s *= factor;
        arr[i].n *= factor;
    }
}

void tc_smart_decay_to(tc_smart_ctx *ctx, int64_t now_sec) {
    double days, factor;
    uint32_t i;
    if (ctx == NULL) return;
    if (ctx->last_decay_sec == 0) {
        ctx->last_decay_sec = now_sec;
        return;
    }
    if (now_sec <= ctx->last_decay_sec) return;
    days = (double)(now_sec - ctx->last_decay_sec) / 86400.0;
    if (days < 0.5) return; /* avoid unnecessary decay churn */
    factor = pow(0.5, days / TC_HALF_LIFE_DAYS);

    decay_array(ctx->genres, ctx->genre_count, factor);
    decay_array(ctx->artists, ctx->artist_count, factor);
    decay_array(ctx->albums, ctx->album_count, factor);
    decay_array(ctx->genre_time, (size_t)ctx->genre_count * TC_TIME_BLOCKS, factor);
    decay_array(ctx->artist_time, (size_t)ctx->artist_count * TC_TIME_BLOCKS, factor);
    decay_array(ctx->album_time, (size_t)ctx->album_count * TC_TIME_BLOCKS, factor);
    decay_array(ctx->genre_mood, (size_t)ctx->genre_count * TC_MOOD_QUADS, factor);
    decay_array(ctx->artist_mood, (size_t)ctx->artist_count * TC_MOOD_QUADS, factor);
    decay_array(ctx->album_mood, (size_t)ctx->album_count * TC_MOOD_QUADS, factor);
    for (i = 0; i < ctx->cell_count; i++) {
        ctx->cells[i].taste.s *= factor;
        ctx->cells[i].taste.n *= factor;
        decay_array(ctx->cells[i].time_cells, TC_TIME_BLOCKS, factor);
        decay_array(ctx->cells[i].mood_cells, TC_MOOD_QUADS, factor);
    }
    ctx->last_decay_sec = now_sec;
}

static void add_sn(tc_sn *sn, double val, double w) {
    sn->s += val * w;
    sn->n += w;
}

static void update_block_conf(tc_block_conf *bc) {
    if (bc->smart_n < 100u || bc->control_n < 20u) {
        bc->z_score = 0.0;
        bc->confident = 0;
        return;
    }
    {
        double ps = (double)bc->smart_early_skips / (double)bc->smart_n;
        double pc = (double)bc->control_early_skips / (double)bc->control_n;
        double pooled = (double)(bc->smart_early_skips + bc->control_early_skips) /
                        (double)(bc->smart_n + bc->control_n);
        double se = sqrt(pooled * (1.0 - pooled) *
                         (1.0 / (double)bc->smart_n + 1.0 / (double)bc->control_n));
        if (se < 1e-9) {
            bc->z_score = 0.0;
            bc->confident = 0;
            return;
        }
        bc->z_score = (pc - ps) / se;
        bc->confident = (bc->z_score > 1.64) ? 1 : 0;
    }
}

void tc_smart_record(tc_smart_ctx *ctx, const tc_event *ev,
                     const tc_track_meta_lite *meta, int private_mode) {
    double tw = 0.0, cw = 0.0, val;
    int b0 = 0, b1 = 0, mq;
    double w0 = 1.0, w1 = 0.0;
    tc_track_cell *cell;
    uint32_t gid, aid, alid;
    int early_skip;
    double p = 0.0;

    if (ctx == NULL || ev == NULL || meta == NULL || private_mode) return;
    if (ev->track_idx >= ctx->track_count) return;

    tc_smart_decay_to(ctx, ev->time_sec);
    val = tc_smart_evidence(ev, &tw, &cw);
    if (tw <= 0.0 && cw <= 0.0) return;

    gid = (meta->genre_id < ctx->genre_count) ? meta->genre_id : 0u;
    aid = (meta->artist_id < ctx->artist_count) ? meta->artist_id : 0u;
    alid = (meta->album_id < ctx->album_count) ? meta->album_id : 0u;

    /* Taste updates */
    if (tw > 0.0) {
        add_sn(&ctx->genres[gid], val, tw);
        add_sn(&ctx->artists[aid], val, tw);
        add_sn(&ctx->albums[alid], val, tw);
    }

    /* Context updates */
    tc_smart_time_split(ev->time_sec, &b0, &w0, &b1, &w1);
    mq = tc_smart_mood_quad(ev->mood_set, ev->mood_e, ev->mood_b);

    if (cw > 0.0) {
        add_sn(&ctx->genre_time[gid * TC_TIME_BLOCKS + b0], val, cw * w0);
        add_sn(&ctx->genre_time[gid * TC_TIME_BLOCKS + b1], val, cw * w1);
        add_sn(&ctx->artist_time[aid * TC_TIME_BLOCKS + b0], val, cw * w0);
        add_sn(&ctx->artist_time[aid * TC_TIME_BLOCKS + b1], val, cw * w1);
        add_sn(&ctx->album_time[alid * TC_TIME_BLOCKS + b0], val, cw * w0);
        add_sn(&ctx->album_time[alid * TC_TIME_BLOCKS + b1], val, cw * w1);

        add_sn(&ctx->genre_mood[gid * TC_MOOD_QUADS + mq], val, cw);
        add_sn(&ctx->artist_mood[aid * TC_MOOD_QUADS + mq], val, cw);
        add_sn(&ctx->album_mood[alid * TC_MOOD_QUADS + mq], val, cw);
    }

    /* Sparse per-track cell (created only when track gets real data). */
    cell = cell_get_or_create(ctx, ev->track_idx);
    if (cell != NULL) {
        if (tw > 0.0) add_sn(&cell->taste, val, tw);
        if (cw > 0.0) {
            add_sn(&cell->time_cells[b0], val, cw * w0);
            add_sn(&cell->time_cells[b1], val, cw * w1);
            add_sn(&cell->mood_cells[mq], val, cw);
        }
        cell->last_played_sec = ev->time_sec;
    }

    /* Rolling vibe drift toward finished tracks, away from skipped. */
    if (val >= 0.9) {
        ctx->vibe_e = clampf(ctx->vibe_e + 0.15f * (meta->mood_e - ctx->vibe_e), -1.0f, 1.0f);
        ctx->vibe_b = clampf(ctx->vibe_b + 0.15f * (meta->mood_b - ctx->vibe_b), -1.0f, 1.0f);
    } else if (val == 0.0) {
        ctx->vibe_e = clampf(ctx->vibe_e - 0.08f * (meta->mood_e - ctx->vibe_e), -1.0f, 1.0f);
        ctx->vibe_b = clampf(ctx->vibe_b - 0.08f * (meta->mood_b - ctx->vibe_b), -1.0f, 1.0f);
    }

    /* Update recent track & artist windows. */
    {
        uint32_t k;
        if (ctx->recent_count < TC_RECENT_MAX) {
            ctx->recent_tracks[ctx->recent_count++] = ev->track_idx;
        } else {
            memmove(ctx->recent_tracks, ctx->recent_tracks + 1,
                    (TC_RECENT_MAX - 1u) * sizeof(uint32_t));
            ctx->recent_tracks[TC_RECENT_MAX - 1u] = ev->track_idx;
        }
        for (k = TC_RECENT_ARTISTS - 1u; k > 0u; k--) {
            ctx->recent_artists[k] = ctx->recent_artists[k - 1u];
        }
        ctx->recent_artists[0] = aid;
        if (ctx->recent_artist_count < TC_RECENT_ARTISTS) {
            ctx->recent_artist_count++;
        }
    }

    /* Confidence tracking: smart vs control early-skip rates. */
    if (ev->total_ms > 0) p = (double)ev->heard_ms / (double)ev->total_ms;
    early_skip = (p < 0.25 || (ev->heard_ms < 30000u && p < 0.5)) ? 1 : 0;
    if (ev->source == TC_SRC_SMART || ev->source == TC_SRC_CONTROL) {
        tc_block_conf *bc = &ctx->block_conf[b0];
        if (ev->source == TC_SRC_SMART) {
            bc->smart_n++;
            if (early_skip) bc->smart_early_skips++;
        } else {
            bc->control_n++;
            if (early_skip) bc->control_early_skips++;
        }
        update_block_conf(bc);
    }
}

static int is_recent_track(const tc_smart_ctx *ctx, uint32_t track_idx,
                           uint32_t limit) {
    uint32_t start = (ctx->recent_count > limit) ? (ctx->recent_count - limit) : 0u;
    uint32_t i;
    for (i = start; i < ctx->recent_count; i++) {
        if (ctx->recent_tracks[i] == track_idx) return 1;
    }
    return 0;
}

static int is_recent_artist(const tc_smart_ctx *ctx, uint32_t artist_id) {
    uint32_t i;
    for (i = 0; i < ctx->recent_artist_count; i++) {
        if (ctx->recent_artists[i] == artist_id) return 1;
    }
    return 0;
}

static double eval_track_weight(const tc_smart_ctx *ctx,
                                const tc_track_meta_lite *m,
                                uint32_t idx, int64_t now_sec,
                                int b0, double w0, int b1, double w1,
                                int mq, int mood_set, float target_e,
                                float target_b, float focus,
                                tc_why_info *why) {
    uint32_t gid = (m->genre_id < ctx->genre_count) ? m->genre_id : 0u;
    uint32_t aid = (m->artist_id < ctx->artist_count) ? m->artist_id : 0u;
    uint32_t alid = (m->album_id < ctx->album_count) ? m->album_id : 0u;
    const tc_track_cell *cell = cell_find(ctx, idx);

    double th_g = tc_smart_theta(ctx->genres[gid].s, ctx->genres[gid].n, 0, 0, TC_GLOBAL_PRIOR);
    double th_ar = tc_smart_theta(ctx->artists[aid].s, ctx->artists[aid].n, 0, 0, th_g);
    double th_al = tc_smart_theta(ctx->albums[alid].s, ctx->albums[alid].n, 0, 0, th_ar);
    double th_tr = tc_smart_theta(cell ? cell->taste.s : 0.0,
                                  cell ? cell->taste.n : 0.0,
                                  m->rated, m->stars, th_al);

    double t_s = (ctx->genre_time[gid * TC_TIME_BLOCKS + b0].s * w0) +
                 (ctx->genre_time[gid * TC_TIME_BLOCKS + b1].s * w1);
    double t_n = (ctx->genre_time[gid * TC_TIME_BLOCKS + b0].n * w0) +
                 (ctx->genre_time[gid * TC_TIME_BLOCKS + b1].n * w1);
    double tf_g = tc_smart_fit(t_s, t_n, ctx->genres[gid].s, ctx->genres[gid].n, 1.0);

    t_s = (ctx->artist_time[aid * TC_TIME_BLOCKS + b0].s * w0) +
          (ctx->artist_time[aid * TC_TIME_BLOCKS + b1].s * w1);
    t_n = (ctx->artist_time[aid * TC_TIME_BLOCKS + b0].n * w0) +
          (ctx->artist_time[aid * TC_TIME_BLOCKS + b1].n * w1);
    double tf_ar = tc_smart_fit(t_s, t_n, ctx->artists[aid].s, ctx->artists[aid].n, tf_g);

    t_s = (ctx->album_time[alid * TC_TIME_BLOCKS + b0].s * w0) +
          (ctx->album_time[alid * TC_TIME_BLOCKS + b1].s * w1);
    t_n = (ctx->album_time[alid * TC_TIME_BLOCKS + b0].n * w0) +
          (ctx->album_time[alid * TC_TIME_BLOCKS + b1].n * w1);
    double tf_al = tc_smart_fit(t_s, t_n, ctx->albums[alid].s, ctx->albums[alid].n, tf_ar);

    double tf_tr = tf_al;
    if (cell != NULL) {
        t_s = cell->time_cells[b0].s * w0 + cell->time_cells[b1].s * w1;
        t_n = cell->time_cells[b0].n * w0 + cell->time_cells[b1].n * w1;
        tf_tr = tc_smart_fit(t_s, t_n, cell->taste.s, cell->taste.n, tf_al);
    }

    double mf_g = tc_smart_fit(ctx->genre_mood[gid * TC_MOOD_QUADS + mq].s,
                               ctx->genre_mood[gid * TC_MOOD_QUADS + mq].n,
                               ctx->genres[gid].s, ctx->genres[gid].n, 1.0);
    double mf_ar = tc_smart_fit(ctx->artist_mood[aid * TC_MOOD_QUADS + mq].s,
                                ctx->artist_mood[aid * TC_MOOD_QUADS + mq].n,
                                ctx->artists[aid].s, ctx->artists[aid].n, mf_g);
    double mf_al = tc_smart_fit(ctx->album_mood[alid * TC_MOOD_QUADS + mq].s,
                                ctx->album_mood[alid * TC_MOOD_QUADS + mq].n,
                                ctx->albums[alid].s, ctx->albums[alid].n, mf_ar);
    double mf_tr = cell ? tc_smart_fit(cell->mood_cells[mq].s,
                                       cell->mood_cells[mq].n,
                                       cell->taste.s, cell->taste.n, mf_al)
                        : mf_al;

    /* Sound match against current vibe / requested mood point. */
    double sound = 1.0;
    if (mood_set) {
        double de = (double)(m->mood_e - target_e);
        double db = (double)(m->mood_b - target_b);
        double dist2 = de * de + db * db;
        sound = exp(-dist2 / 1.5);
        if (sound < 0.25) sound = 0.25;
    }

    double days = 30.0;
    if (cell != NULL && cell->last_played_sec > 0 && now_sec > cell->last_played_sec) {
        days = (double)(now_sec - cell->last_played_sec) / 86400.0;
    } else if (cell != NULL && cell->last_played_sec == now_sec) {
        days = 0.0;
    }
    double fresh = tc_smart_freshness(days);
    uint32_t at = ctx->artist_tracks[aid];
    double cat = (at > 1u) ? (1.0 / sqrt((double)at)) : 1.0;
    double apen = is_recent_artist(ctx, aid) ? 0.2 : 1.0;

    double w = pow(th_tr * tf_tr * (mf_tr * sound), (double)focus) *
               fresh * cat * apen;
    if (why != NULL) {
        why->track_idx = idx;
        why->theta = th_tr;
        why->time_fit = tf_tr;
        why->mood_fit = mf_tr;
        why->sound_match = sound;
        why->freshness = fresh;
        why->artist_penalty = apen;
        why->catalogue_norm = cat;
        why->weight = w;
    }
    return w;
}

uint32_t tc_smart_pick(tc_smart_ctx *ctx, const tc_track_meta_lite *tracks,
                       uint32_t track_count, int64_t now_sec,
                       int mood_set, float mood_e, float mood_b,
                       int lift_mode, float focus, int *out_is_control) {
    uint32_t recent_limit;
    uint32_t eligible_count = 0;
    uint32_t i;
    int is_ctrl = 0;
    int b0 = 0, b1 = 0, mq;
    double w0 = 1.0, w1 = 0.0;
    float target_e = mood_set ? mood_e : ctx->vibe_e;
    float target_b = mood_set ? mood_b : ctx->vibe_b;
    double total_w = 0.0;
    uint32_t chosen = 0;

    if (out_is_control) *out_is_control = 0;
    if (ctx == NULL || tracks == NULL || track_count == 0) return 0u;

    if (lift_mode) {
        target_b = clampf(target_b + 0.4f, -1.0f, 1.0f);
    }

    recent_limit = track_count / 4u;
    if (recent_limit > TC_RECENT_MAX) recent_limit = TC_RECENT_MAX;

    /* Count eligible tracks. */
    for (i = 0; i < track_count; i++) {
        if (!tracks[i].blocked && !is_recent_track(ctx, i, recent_limit)) {
            eligible_count++;
        }
    }
    if (eligible_count == 0) {
        /* Fallback if everything is recent or blocked. */
        recent_limit = 0;
        for (i = 0; i < track_count; i++) {
            if (!tracks[i].blocked) eligible_count++;
        }
    }
    if (eligible_count == 0) return 0u;

    tc_smart_time_split(now_sec, &b0, &w0, &b1, &w1);
    mq = tc_smart_mood_quad(mood_set, target_e, target_b);

    /* With probability 0.1, pick uniformly at random as a control pick. */
    if (rng_unit(&ctx->rng_state) < 0.1) {
        uint32_t pick_n = (uint32_t)(rng_unit(&ctx->rng_state) * (double)eligible_count);
        uint32_t seen = 0;
        is_ctrl = 1;
        for (i = 0; i < track_count; i++) {
            if (tracks[i].blocked || is_recent_track(ctx, i, recent_limit)) continue;
            if (seen == pick_n) {
                chosen = i;
                break;
            }
            seen++;
        }
        (void)eval_track_weight(ctx, &tracks[chosen], chosen, now_sec,
                                b0, w0, b1, w1, mq, mood_set,
                                target_e, target_b, focus, &ctx->last_why);
        ctx->last_why.is_control = 1;
        if (out_is_control) *out_is_control = 1;
        return chosen;
    }

    /* Two-pass zero-allocation weighted sampling (fits 50k+ tracks & Cardputer). */
    for (i = 0; i < track_count; i++) {
        if (tracks[i].blocked || is_recent_track(ctx, i, recent_limit)) continue;
        total_w += eval_track_weight(ctx, &tracks[i], i, now_sec,
                                     b0, w0, b1, w1, mq, mood_set,
                                     target_e, target_b, focus, NULL);
    }
    if (total_w <= 0.0) {
        chosen = 0u;
    } else {
        double r = rng_unit(&ctx->rng_state) * total_w;
        double acc = 0.0;
        for (i = 0; i < track_count; i++) {
            if (tracks[i].blocked || is_recent_track(ctx, i, recent_limit)) continue;
            acc += eval_track_weight(ctx, &tracks[i], i, now_sec,
                                     b0, w0, b1, w1, mq, mood_set,
                                     target_e, target_b, focus, &ctx->last_why);
            chosen = i;
            if (acc >= r) break;
        }
    }
    ctx->last_why.is_control = is_ctrl;
    if (out_is_control) *out_is_control = is_ctrl;
    return chosen;
}

int tc_smart_block_confident(const tc_smart_ctx *ctx, int block) {
    if (ctx == NULL || block < 0 || block >= TC_TIME_BLOCKS) return 0;
    return ctx->block_conf[block].confident;
}

tc_status tc_event_log_append(const char *path, const tc_event *ev) {
    FILE *fp;
    if (path == NULL || ev == NULL) return TC_ERR_INVALID;
    fp = tc_file_open(path, "a");
    if (fp == NULL) return TC_ERR_IO;
    if (fprintf(fp, "%lld\t%u\t%d\t%u\t%u\t%d\t%d\t%.3f\t%.3f\t%.3f\t%.3f\n",
                (long long)ev->time_sec,
                (unsigned int)ev->track_idx,
                (int)ev->source,
                (unsigned int)ev->heard_ms,
                (unsigned int)ev->total_ms,
                (int)ev->end_reason,
                ev->mood_set ? 1 : 0,
                (double)ev->mood_e,
                (double)ev->mood_b,
                (double)ev->vibe_e,
                (double)ev->vibe_b) < 0 ||
        fflush(fp) != 0 || fclose(fp) != 0) {
        return TC_ERR_IO;
    }
    return TC_OK;
}

tc_status tc_event_log_rebuild(tc_smart_ctx *ctx, const char *path,
                               const tc_track_meta_lite *tracks,
                               uint32_t track_count) {
    FILE *fp;
    char line[256];
    if (ctx == NULL || path == NULL || tracks == NULL) return TC_ERR_INVALID;
    tc_smart_reset(ctx);
    fp = tc_file_open(path, "r");
    if (fp == NULL) return TC_OK; /* empty history */

    while (fgets(line, sizeof(line), fp) != NULL) {
        long long tsec = 0;
        unsigned int tidx = 0, heard = 0, total = 0;
        int src = 0, endr = 0, mset = 0;
        float me = 0, mb = 0, ve = 0, vb = 0;
        if (sscanf(line, "%lld\t%u\t%d\t%u\t%u\t%d\t%d\t%f\t%f\t%f\t%f",
                   &tsec, &tidx, &src, &heard, &total, &endr,
                   &mset, &me, &mb, &ve, &vb) == 11) {
            if (tidx < track_count) {
                tc_event ev;
                memset(&ev, 0, sizeof(ev));
                ev.time_sec = (int64_t)tsec;
                ev.track_idx = tidx;
                ev.source = (tc_ev_source)src;
                ev.heard_ms = heard;
                ev.total_ms = total;
                ev.end_reason = (tc_end_reason)endr;
                ev.mood_set = mset;
                ev.mood_e = me;
                ev.mood_b = mb;
                ev.vibe_e = ve;
                ev.vibe_b = vb;
                tc_smart_record(ctx, &ev, &tracks[tidx], 0);
            }
        }
    }
    fclose(fp);
    return TC_OK;
}

void tc_smart_format_why(const tc_smart_ctx *ctx, char *out, size_t out_cap) {
    const tc_why_info *w;
    if (ctx == NULL || out == NULL || out_cap == 0) return;
    w = &ctx->last_why;
    snprintf(out, out_cap,
             "OK\n"
             "track_idx\t%u\n"
             "source\t%s\n"
             "theta\t%.3f\n"
             "time_fit\t%.3f\n"
             "mood_fit\t%.3f\n"
             "sound_match\t%.3f\n"
             "freshness\t%.3f\n"
             "artist_penalty\t%.3f\n"
             "catalogue_norm\t%.3f\n"
             "weight\t%.4f\n"
             ".\n",
             (unsigned int)w->track_idx,
             w->is_control ? "control" : "smart",
             w->theta, w->time_fit, w->mood_fit, w->sound_match,
             w->freshness, w->artist_penalty, w->catalogue_norm, w->weight);
}

/* Index with the best score in this block, or UINT32_MAX if none has any. */
static uint32_t best_index_for_block(const tc_sn *arr, uint32_t count, int block) {
    uint32_t i, best = UINT32_MAX;
    double best_score = 0.0;
    for (i = 0; i < count; i++) {
        const tc_sn *cell = &arr[(size_t)i * TC_TIME_BLOCKS + (size_t)block];
        double score = (cell->n > 0.0) ? (cell->s / (cell->n + 2.0)) : 0.0;
        if (score > best_score) {
            best_score = score;
            best = i;
        }
    }
    return best;
}

void tc_smart_format_top(const tc_smart_ctx *ctx, int block,
                         char *out, size_t out_cap) {
    const tc_block_conf *bc;
    size_t pos;
    uint32_t best_g, best_ar, best_al;
    uint32_t best_tr = UINT32_MAX;
    double best_tr_score = 0.0;
    uint32_t i;

    if (out == NULL || out_cap == 0) return;
    if (ctx == NULL || block < 0 || block >= TC_TIME_BLOCKS) {
        snprintf(out, out_cap, "ERR\tBAD_ARG\tblock must be 0..11\n");
        return;
    }
    bc = &ctx->block_conf[block];
    pos = (size_t)snprintf(out, out_cap,
                           "OK\nblock\t%d\nsmart_n\t%u\ncontrol_n\t%u\nstatus\t%s\n",
                           block, (unsigned int)bc->smart_n,
                           (unsigned int)bc->control_n,
                           bc->confident ? "confident" : "learning");
    if (ctx->cell_count == 0u) {
        snprintf(out + pos, out_cap - pos, "empty\tNo listening history yet\n.\n");
        return;
    }
    best_g = best_index_for_block(ctx->genre_time, ctx->genre_count, block);
    best_ar = best_index_for_block(ctx->artist_time, ctx->artist_count, block);
    best_al = best_index_for_block(ctx->album_time, ctx->album_count, block);
    for (i = 0; i < ctx->cell_count; i++) {
        const tc_sn *cell = &ctx->cells[i].time_cells[block];
        double score = (cell->n > 0.0) ? (cell->s / (cell->n + 2.0)) : 0.0;
        if (score > best_tr_score) {
            best_tr_score = score;
            best_tr = ctx->cells[i].track_idx;
        }
    }
    if (best_tr == UINT32_MAX) { /* nothing was enjoyed in this block yet */
        snprintf(out + pos, out_cap - pos, "empty\tNo listening history yet\n.\n");
        return;
    }
    snprintf(out + pos, out_cap - pos,
             "genre\t%u\nartist\t%u\nalbum\t%u\ntrack\t%u\n.\n",
             (unsigned int)best_g, (unsigned int)best_ar,
             (unsigned int)best_al, (unsigned int)best_tr);
}
