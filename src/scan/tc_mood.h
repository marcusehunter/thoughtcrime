/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#ifndef TC_MOOD_H
#define TC_MOOD_H

/*
 * Streaming mood feature estimator.
 * Computes energy and brightness in [-1.0, 1.0] from loudness, onset density
 * (tempo proxy), high-frequency energy ratio (spectrum proxy), and low/mid
 * balance (key/harmonic warmth proxy).
 * Pure ISO C11, bounded fixed memory.
 */

#include <stddef.h>
#include <stdint.h>

typedef struct tc_mood_state {
    uint32_t sample_rate;
    uint32_t channels;
    uint64_t total_frames;

    double sum_sq;
    double sum_hf_sq;
    double sum_zc;
    float prev_mono;

    /* Onset detection over ~50 ms windows. */
    uint32_t win_frames;
    uint32_t win_count;
    double win_sq;
    double prev_win_rms;
    uint32_t onset_count;
    uint32_t total_windows;

    /* Low/high band balance via simple 1-pole filter. */
    float lp_state;
    double sum_low_sq;
} tc_mood_state;

void tc_mood_init(tc_mood_state *s, uint32_t sample_rate, uint32_t channels);
void tc_mood_feed_f32(tc_mood_state *s, const float *interleaved,
                      size_t frames);
void tc_mood_finish(const tc_mood_state *s, float integrated_lufs,
                    float *out_energy, float *out_brightness);

#endif /* TC_MOOD_H */
