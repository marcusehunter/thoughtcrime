/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "daemon/tc_audio_engine.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static float db_to_linear(float db) {
    return (float)pow(10.0, (double)db / 20.0);
}

static float clampf(float x, float lo, float hi) {
    if (x < lo) return lo;
    if (x > hi) return hi;
    return x;
}

float tc_engine_compute_gain(tc_rg_mode mode, float preamp_db, int clip_prevent,
                             const tc_track_spec *spec) {
    float rg_db = 0.0f;
    float peak = 0.0f;
    float gain;

    if (spec != NULL) {
        if (mode == TC_RG_TRACK) {
            rg_db = spec->rg_track_gain_db;
            peak = spec->rg_track_peak;
        } else if (mode == TC_RG_ALBUM) {
            rg_db = spec->rg_album_gain_db;
            peak = spec->rg_album_peak;
        }
    }
    gain = db_to_linear(rg_db + preamp_db);
    if (clip_prevent && peak > 0.0f && gain * peak > 1.0f) {
        gain = 1.0f / peak;
    }
    return gain;
}

tc_status tc_engine_init(tc_audio_engine *e, uint32_t out_rate,
                         uint32_t out_channels, uint32_t ring_ms) {
    size_t min_frames;
    if (e == NULL || out_rate == 0 || out_channels == 0 || out_channels > 8u) {
        return TC_ERR_INVALID;
    }
    if (ring_ms == 0) ring_ms = 1000u;
    memset(e, 0, sizeof(*e));
    e->out_rate = out_rate;
    e->out_channels = out_channels;
    e->ring_ms = ring_ms;
    e->rg_mode = TC_RG_TRACK;
    e->preamp_db = 0.0f;
    e->clip_prevent = 1;
    e->fade_total_frames = out_rate / 100u; /* 10 ms */
    if (e->fade_total_frames == 0) e->fade_total_frames = 1u;

    atomic_init(&e->volume, 1.0f);
    atomic_init(&e->paused, 0);
    atomic_init(&e->fade_req, 0);
    atomic_init(&e->fade_done, 0);
    atomic_init(&e->underruns, 0u);
    atomic_init(&e->rendered_frames, 0u);

    min_frames = ((size_t)out_rate * (size_t)ring_ms) / 1000u;
    if (min_frames < 256u) min_frames = 256u;
    if (!tc_ring_init(&e->ring, min_frames, out_channels)) {
        return TC_ERR_NO_MEMORY;
    }
    return TC_OK;
}

void tc_engine_free(tc_audio_engine *e) {
    if (e == NULL) return;
    if (e->cur_open) tc_decoder_close(&e->cur);
    if (e->next_open) tc_decoder_close(&e->next);
    tc_ring_free(&e->ring);
    memset(e, 0, sizeof(*e));
}

void tc_engine_cancel_next(tc_audio_engine *e) {
    if (e == NULL) return;
    if (e->next_open) tc_decoder_close(&e->next);
    e->next_open = 0;
    e->next_requested = 0;
}

void tc_engine_set_next_callback(tc_audio_engine *e, tc_next_track_fn cb,
                                 void *userdata) {
    if (e == NULL) return;
    e->next_cb = cb;
    e->next_userdata = userdata;
}

void tc_engine_set_rg(tc_audio_engine *e, tc_rg_mode mode, float preamp_db,
                      int clip_prevent) {
    if (e == NULL) return;
    e->rg_mode = mode;
    e->preamp_db = preamp_db;
    e->clip_prevent = clip_prevent ? 1 : 0;
}

void tc_engine_set_volume(tc_audio_engine *e, float linear_vol) {
    if (e == NULL) return;
    atomic_store_explicit(&e->volume, clampf(linear_vol, 0.0f, 1.0f),
                          memory_order_relaxed);
}

void tc_engine_set_paused(tc_audio_engine *e, int paused) {
    if (e == NULL) return;
    atomic_store_explicit(&e->paused, paused ? 1 : 0, memory_order_release);
}

void tc_engine_request_fade_out(tc_audio_engine *e) {
    if (e == NULL) return;
    e->fade_pos_frames = 0;
    atomic_store_explicit(&e->fade_done, 0, memory_order_release);
    atomic_store_explicit(&e->fade_req, 1, memory_order_release);
}

tc_status tc_engine_play_track(tc_audio_engine *e, const tc_track_spec *spec) {
    tc_decoder dec;
    tc_status st;
    if (e == NULL || spec == NULL) return TC_ERR_INVALID;

    st = tc_decoder_open(&dec, spec->path);
    if (st != TC_OK) return st;

    if (e->cur_open) tc_decoder_close(&e->cur);
    if (e->next_open) tc_decoder_close(&e->next);
    e->cur = dec;
    e->cur_open = 1;
    e->cur_gain = tc_engine_compute_gain(e->rg_mode, e->preamp_db,
                                         e->clip_prevent, spec);
    e->next_open = 0;
    e->next_requested = 0;
    e->resample_pos = 0.0;
    e->has_prev_frame = 0;
    tc_ring_reset(&e->ring);
    atomic_store_explicit(&e->fade_req, 0, memory_order_release);
    atomic_store_explicit(&e->fade_done, 0, memory_order_release);
    return TC_OK;
}

tc_status tc_engine_seek_frame(tc_audio_engine *e, uint64_t frame) {
    tc_status st;
    if (e == NULL || !e->cur_open) return TC_ERR_INVALID;
    st = tc_decoder_seek_frame(&e->cur, frame);
    if (st != TC_OK) return st;
    e->resample_pos = 0.0;
    e->has_prev_frame = 0;
    tc_ring_reset(&e->ring);
    atomic_store_explicit(&e->fade_req, 0, memory_order_release);
    atomic_store_explicit(&e->fade_done, 0, memory_order_release);
    return TC_OK;
}

static void maybe_preopen_next(tc_audio_engine *e) {
    uint64_t remain;
    uint64_t five_sec;
    tc_track_spec spec;

    if (!e->cur_open || e->next_open || e->next_requested || e->next_cb == NULL) {
        return;
    }
    if (e->cur.total_frames == 0 || e->cur.sample_rate == 0) {
        return;
    }
    five_sec = (uint64_t)e->cur.sample_rate * 5ULL;
    remain = (e->cur.total_frames > e->cur.cursor_frame)
                 ? (e->cur.total_frames - e->cur.cursor_frame)
                 : 0u;
    if (remain <= five_sec) {
        e->next_requested = 1;
        if (e->next_cb(e->next_userdata, &spec)) {
            if (tc_decoder_open(&e->next, spec.path) == TC_OK) {
                e->next_open = 1;
                e->next_gain = tc_engine_compute_gain(
                    e->rg_mode, e->preamp_db, e->clip_prevent, &spec);
            }
        }
    }
}

static size_t decode_and_write_chunk(tc_audio_engine *e, size_t want_out) {
    float in_buf[512 * 8];
    float out_buf[512 * 8];
    size_t written = 0;
    uint32_t c;

    if (!e->cur_open || want_out == 0) return 0;

    /* Fast path: matching sample rate and channel count (bit-exact lossless join). */
    if (e->cur.sample_rate == e->out_rate && e->cur.channels == e->out_channels) {
        size_t chunk = (want_out < 512u) ? want_out : 512u;
        size_t got = tc_decoder_read_f32(&e->cur, in_buf, chunk);
        if (got == 0) return 0;
        {
            size_t total_s = got * e->out_channels;
            size_t i;
            float g = e->cur_gain;
            for (i = 0; i < total_s; i++) {
                out_buf[i] = clampf(in_buf[i] * g, -1.0f, 1.0f);
            }
        }
        return tc_ring_write(&e->ring, out_buf, got);
    }

    /* Resampling / channel mapping path (linear interpolation). */
    {
        double ratio = (double)e->cur.sample_rate / (double)e->out_rate;
        size_t in_frames = tc_decoder_read_f32(&e->cur, in_buf, 256u);
        size_t in_idx = 0;
        if (in_frames == 0) return 0;

        while (written < want_out && written < 512u) {
            double pos = e->resample_pos;
            size_t idx0 = (size_t)pos;
            double frac = pos - (double)idx0;
            if (idx0 >= in_frames) {
                e->resample_pos -= (double)in_frames;
                break;
            }
            for (c = 0; c < e->out_channels; c++) {
                uint32_t sc = (c < e->cur.channels) ? c : 0u;
                float s0 = in_buf[idx0 * e->cur.channels + sc];
                float s1 = (idx0 + 1u < in_frames)
                               ? in_buf[(idx0 + 1u) * e->cur.channels + sc]
                               : s0;
                float v = (float)((double)s0 + ((double)s1 - (double)s0) * frac);
                out_buf[written * e->out_channels + c] =
                    clampf(v * e->cur_gain, -1.0f, 1.0f);
            }
            written++;
            e->resample_pos += ratio;
            (void)in_idx;
        }
        if (written > 0) {
            return tc_ring_write(&e->ring, out_buf, written);
        }
    }
    return 0;
}

size_t tc_engine_pump(tc_audio_engine *e, size_t max_frames) {
    size_t total_pushed = 0;
    if (e == NULL) return 0;

    while (total_pushed < max_frames) {
        size_t avail = tc_ring_avail_write(&e->ring);
        size_t want = max_frames - total_pushed;
        size_t pushed;
        if (avail == 0) break;
        if (want > avail) want = avail;

        maybe_preopen_next(e);
        pushed = decode_and_write_chunk(e, want);
        if (pushed == 0) {
            /* Seamless gapless transition to pre-opened next track. */
            if (!e->next_open) {
                /* Try callback one last time for short tracks (< 5 s). */
                tc_track_spec spec;
                if (!e->next_requested && e->next_cb != NULL &&
                    e->next_cb(e->next_userdata, &spec)) {
                    if (tc_decoder_open(&e->next, spec.path) == TC_OK) {
                        e->next_open = 1;
                        e->next_gain = tc_engine_compute_gain(
                            e->rg_mode, e->preamp_db, e->clip_prevent, &spec);
                    }
                }
                e->next_requested = 1;
            }
            if (e->next_open) {
                if (e->cur_open) tc_decoder_close(&e->cur);
                e->cur = e->next;
                e->cur_gain = e->next_gain;
                e->cur_open = 1;
                memset(&e->next, 0, sizeof(e->next));
                e->next_open = 0;
                e->next_requested = 0;
                e->resample_pos = 0.0;
                e->has_prev_frame = 0;
                e->transition_count++;
                continue;
            }
            break;
        }
        total_pushed += pushed;
    }
    return total_pushed;
}

void tc_engine_render_callback(tc_audio_engine *e, float *out, size_t frames) {
    size_t got, i, total_s;
    float vol;
    int fade;

    if (out == NULL || frames == 0) return;
    if (e == NULL || atomic_load_explicit(&e->paused, memory_order_acquire)) {
        memset(out, 0, frames * (e ? e->out_channels : 2u) * sizeof(float));
        return;
    }

    got = tc_ring_read(&e->ring, out, frames);
    if (got < frames) {
        memset(out + got * e->out_channels, 0,
               (frames - got) * e->out_channels * sizeof(float));
        atomic_fetch_add_explicit(&e->underruns, 1u, memory_order_relaxed);
    }

    vol = atomic_load_explicit(&e->volume, memory_order_relaxed);
    fade = atomic_load_explicit(&e->fade_req, memory_order_acquire);

    if (fade) {
        uint32_t c;
        for (i = 0; i < frames; i++) {
            float f = 0.0f;
            if (e->fade_pos_frames < e->fade_total_frames) {
                f = 1.0f - ((float)e->fade_pos_frames /
                            (float)e->fade_total_frames);
                e->fade_pos_frames++;
            } else {
                atomic_store_explicit(&e->fade_done, 1, memory_order_release);
            }
            for (c = 0; c < e->out_channels; c++) {
                out[i * e->out_channels + c] *= vol * f;
            }
        }
    } else if (vol != 1.0f) {
        total_s = frames * e->out_channels;
        for (i = 0; i < total_s; i++) {
            out[i] *= vol;
        }
    }

    atomic_fetch_add_explicit(&e->rendered_frames, (uint64_t)frames,
                              memory_order_relaxed);
}
