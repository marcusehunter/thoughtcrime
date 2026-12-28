/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#ifndef TC_AUDIO_ENGINE_H
#define TC_AUDIO_ENGINE_H

/*
 * Gapless audio engine contract.
 *
 * - Fixed output sample rate (default 48000 Hz, 2 channels) with resampling.
 * - 1000 ms lock-free ring buffer (configurable for Cardputer, e.g. 250 ms).
 * - Requests and opens next track 5 seconds before current track EOF.
 * - ReplayGain: track (default), album, or off; preamp dB; clip prevention.
 * - Master volume is applied AFTER the ring buffer (instant response).
 * - 10 ms fade-out + buffer flush on skip or seek.
 * - Render callback performs ZERO allocation and ZERO locking.
 */

#include "daemon/tc_decoder.h"
#include "daemon/tc_ring.h"
#include "platform/tc_platform.h"

#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>

typedef enum tc_rg_mode {
    TC_RG_TRACK = 0,
    TC_RG_ALBUM = 1,
    TC_RG_OFF   = 2
} tc_rg_mode;

typedef struct tc_track_spec {
    char path[1024];
    float rg_track_gain_db;
    float rg_track_peak;
    float rg_album_gain_db;
    float rg_album_peak;
} tc_track_spec;

typedef int (*tc_next_track_fn)(void *userdata, tc_track_spec *out_spec);

typedef struct tc_audio_engine {
    uint32_t out_rate;
    uint32_t out_channels;
    uint32_t ring_ms;
    tc_ring ring;

    /* ReplayGain settings */
    tc_rg_mode rg_mode;
    float preamp_db;
    int clip_prevent;

    /* Post-buffer volume and fade state (atomic for lock-free callback). */
    _Atomic float volume;
    _Atomic int paused;
    _Atomic int fade_req;       /* 1 = trigger 10 ms fade-out */
    _Atomic int fade_done;      /* 1 = fade completed, ready to flush */
    uint32_t fade_total_frames;
    uint32_t fade_pos_frames;
    _Atomic uint64_t underruns;
    _Atomic uint64_t rendered_frames;

    /* Producer-side decoder & gapless pre-open state */
    tc_decoder cur;
    int cur_open;
    float cur_gain;
    tc_decoder next;
    int next_open;
    int next_requested;
    float next_gain;
    uint64_t transition_count;

    /* Linear resampler state (producer side) */
    double resample_pos;
    float prev_frame[8];
    int has_prev_frame;

    tc_next_track_fn next_cb;
    void *next_userdata;
} tc_audio_engine;

tc_status tc_engine_init(tc_audio_engine *e, uint32_t out_rate,
                         uint32_t out_channels, uint32_t ring_ms);
void tc_engine_free(tc_audio_engine *e);

/* Discards a pre-opened track after queue or preference changes. Producer only. */
void tc_engine_cancel_next(tc_audio_engine *e);
void tc_engine_set_next_callback(tc_audio_engine *e, tc_next_track_fn cb,
                                 void *userdata);
void tc_engine_set_rg(tc_audio_engine *e, tc_rg_mode mode, float preamp_db,
                      int clip_prevent);
void tc_engine_set_volume(tc_audio_engine *e, float linear_vol);
void tc_engine_set_paused(tc_audio_engine *e, int paused);

/* Opens track immediately, discarding prepared next track and flushing ring. */
tc_status tc_engine_play_track(tc_audio_engine *e, const tc_track_spec *spec);

/* Requests 10 ms fade-out; call tc_engine_seek_now/flush once faded (or headless). */
void tc_engine_request_fade_out(tc_audio_engine *e);
tc_status tc_engine_seek_frame(tc_audio_engine *e, uint64_t frame);

/* Computes linear gain applying ReplayGain, preamp, and clip prevention. */
float tc_engine_compute_gain(tc_rg_mode mode, float preamp_db, int clip_prevent,
                             const tc_track_spec *spec);

/* Producer step: decodes, applies RG, resamples, opens next 5 s early, fills ring. */
size_t tc_engine_pump(tc_audio_engine *e, size_t max_frames);

/*
 * Real-time audio callback (consumer): zero locks, zero allocation.
 * Reads from ring, applies post-buffer volume and 10 ms fade-out if requested.
 */
void tc_engine_render_callback(tc_audio_engine *e, float *out, size_t frames);

/* Optional miniaudio device backend (desktop/mobile). */
typedef struct tc_audio_device tc_audio_device;
tc_status tc_audio_device_start(tc_audio_engine *e, tc_audio_device **out_dev);
/* Starts miniaudio null (virtual) backend for headless real-callback testing. */
tc_status tc_audio_device_start_null(tc_audio_engine *e, tc_audio_device **out_dev);
void tc_audio_device_stop(tc_audio_device *dev);

#endif /* TC_AUDIO_ENGINE_H */
