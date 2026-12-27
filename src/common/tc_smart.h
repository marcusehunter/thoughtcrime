/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#ifndef TC_SMART_H
#define TC_SMART_H

/*
 * Pure C11 listening algorithm ("smart shuffle") matching docs/SPEC.md.
 * - Injected clock (Unix seconds) and PRNG seed (xorshift64*).
 * - Zero OS dependencies (Cardputer-safe).
 * - Sparse track context cells: allocated only once a track has data.
 * - Append-only events.log with full stats rebuild.
 */

#include "platform/tc_platform.h"

#include <stddef.h>
#include <stdint.h>

#define TC_TIME_BLOCKS      12  /* 6 x 4h blocks * (weekday, weekend) */
#define TC_MOOD_QUADS       5   /* 4 quadrants + "not set" (4) */
#define TC_RECENT_MAX       50
#define TC_RECENT_ARTISTS   3
#define TC_GLOBAL_PRIOR     0.6
#define TC_HALF_LIFE_DAYS   180.0
#define TC_CONF_WINDOW_DAYS 90.0

typedef enum tc_ev_source {
    TC_SRC_SMART   = 0,
    TC_SRC_CONTROL = 1,
    TC_SRC_MANUAL  = 2,
    TC_SRC_QUEUE   = 3,
    TC_SRC_ORDER   = 4
} tc_ev_source;

typedef enum tc_end_reason {
    TC_END_FINISH = 0,
    TC_END_SKIP   = 1,
    TC_END_REPEAT = 2,
    TC_END_PAUSE  = 3,
    TC_END_QUIT   = 4,
    TC_END_ERROR  = 5,
    TC_END_UNPLUG = 6
} tc_end_reason;

typedef struct tc_event {
    int64_t time_sec;
    uint32_t track_idx;
    tc_ev_source source;
    uint32_t heard_ms;
    uint32_t total_ms;
    tc_end_reason end_reason;
    int mood_set;
    float mood_e;
    float mood_b;
    float vibe_e;
    float vibe_b;
} tc_event;

typedef struct tc_track_meta_lite {
    uint32_t genre_id;
    uint32_t artist_id;
    uint32_t album_id;
    float mood_e;
    float mood_b;
    int blocked;
    int rated;
    uint8_t stars; /* 1..5 when rated */
} tc_track_meta_lite;

typedef struct tc_sn {
    double s;
    double n;
} tc_sn;

/* Sparse per-track context cell: allocated ONLY for tracks with events. */
typedef struct tc_track_cell {
    uint32_t track_idx;
    tc_sn taste;
    tc_sn time_cells[TC_TIME_BLOCKS];
    tc_sn mood_cells[TC_MOOD_QUADS];
    int64_t last_played_sec;
} tc_track_cell;

typedef struct tc_block_conf {
    uint32_t smart_n;
    uint32_t smart_early_skips;
    uint32_t control_n;
    uint32_t control_early_skips;
    double z_score;
    int confident;
} tc_block_conf;

typedef struct tc_why_info {
    uint32_t track_idx;
    int is_control;
    double theta;
    double time_fit;
    double mood_fit;
    double sound_match;
    double freshness;
    double artist_penalty;
    double catalogue_norm;
    double weight;
} tc_why_info;

typedef struct tc_smart_ctx {
    uint64_t rng_state;
    int64_t last_decay_sec;

    uint32_t genre_count;
    uint32_t artist_count;
    uint32_t album_count;
    uint32_t track_count;

    tc_sn *genres;
    tc_sn *artists;
    tc_sn *albums;
    tc_sn *genre_time;   /* genre_count * 12 */
    tc_sn *artist_time;  /* artist_count * 12 */
    tc_sn *album_time;   /* album_count * 12 */
    tc_sn *genre_mood;   /* genre_count * 5 */
    tc_sn *artist_mood;  /* artist_count * 5 */
    tc_sn *album_mood;   /* album_count * 5 */
    uint32_t *artist_tracks; /* catalogue size per artist */

    /* Sparse hash table of track context cells */
    tc_track_cell *cells;
    uint32_t cell_count;
    uint32_t cell_cap;
    uint32_t *cell_index; /* maps track_idx -> slot+1 (0 = no cell) */
    uint32_t cell_index_cap;

    /* Rolling vibe on mood pad */
    float vibe_e;
    float vibe_b;

    /* Recent history */
    uint32_t recent_tracks[TC_RECENT_MAX];
    uint32_t recent_count;
    uint32_t recent_artists[TC_RECENT_ARTISTS];
    uint32_t recent_artist_count;

    /* 90-day confidence tracking per time block */
    tc_block_conf block_conf[TC_TIME_BLOCKS];

    tc_why_info last_why;
} tc_smart_ctx;

tc_status tc_smart_init(tc_smart_ctx *ctx, uint64_t seed,
                        uint32_t genres, uint32_t artists,
                        uint32_t albums, uint32_t tracks);
void tc_smart_free(tc_smart_ctx *ctx);
void tc_smart_reset(tc_smart_ctx *ctx);

/* Sets artist catalogue track counts (used for 1/sqrt(artisttracks)). */
void tc_smart_set_artist_tracks(tc_smart_ctx *ctx, uint32_t artist_id,
                                uint32_t count);

/* Pure formula helpers (unit-testable directly). */
double tc_smart_evidence(const tc_event *ev, double *out_taste_w,
                         double *out_ctx_w);
double tc_smart_theta(double s, double n, int rated, uint8_t stars,
                      double parent_theta);
double tc_smart_fit(double cell_s, double cell_n, double node_s, double node_n,
                    double parent_fit);
double tc_smart_freshness(double days_since_played);
void tc_smart_time_split(int64_t unix_sec, int *b0, double *w0,
                         int *b1, double *w1);
int tc_smart_mood_quad(int mood_set, float e, float b);

/* Applies half-life decay (180 days) up to now_sec. */
void tc_smart_decay_to(tc_smart_ctx *ctx, int64_t now_sec);

/* Records a listening event (respects private_mode = skip). */
void tc_smart_record(tc_smart_ctx *ctx, const tc_event *ev,
                     const tc_track_meta_lite *meta, int private_mode);

/*
 * Picks the next track using docs/SPEC.md formula.
 * Returns track index (or 0 if library empty). Populates ctx->last_why.
 */
uint32_t tc_smart_pick(tc_smart_ctx *ctx, const tc_track_meta_lite *tracks,
                       uint32_t track_count, int64_t now_sec,
                       int mood_set, float mood_e, float mood_b,
                       int lift_mode, float focus, int *out_is_control);

/* Updates confidence test status (smart vs control early-skip rate). */
int tc_smart_block_confident(const tc_smart_ctx *ctx, int block);

/* Append-only events.log helpers. */
tc_status tc_event_log_append(const char *path, const tc_event *ev);
tc_status tc_event_log_rebuild(tc_smart_ctx *ctx, const char *path,
                               const tc_track_meta_lite *tracks,
                               uint32_t track_count);

/* Formats last pick's WHY factors into tab-separated lines ending with ".". */
void tc_smart_format_why(const tc_smart_ctx *ctx, char *out, size_t out_cap);

/*
 * Formats TOP summary for time block (0..11) as UTF-8 tab-separated lines
 * ending with ".". Matches the Time tab view directly.
 */
void tc_smart_format_top(const tc_smart_ctx *ctx, int block,
                         char *out, size_t out_cap);

#endif /* TC_SMART_H */
