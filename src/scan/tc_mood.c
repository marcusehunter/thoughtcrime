/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "tc_mood.h"

#include <math.h>
#include <string.h>

static float clampf(float x, float lo, float hi) {
    if (x < lo) return lo;
    if (x > hi) return hi;
    return x;
}

void tc_mood_init(tc_mood_state *s, uint32_t sample_rate, uint32_t channels) {
    if (s == NULL) {
        return;
    }
    memset(s, 0, sizeof(*s));
    s->sample_rate = (sample_rate > 0) ? sample_rate : 44100u;
    s->channels = (channels > 0) ? channels : 1u;
    s->win_frames = s->sample_rate / 20u; /* 50 ms window */
    if (s->win_frames == 0) {
        s->win_frames = 1u;
    }
}

void tc_mood_feed_f32(tc_mood_state *s, const float *interleaved,
                      size_t frames) {
    size_t i;
    uint32_t c;
    const float lp_alpha = 0.08f; /* crude low-pass (~600 Hz @ 44.1 kHz) */

    if (s == NULL || interleaved == NULL || frames == 0 || s->channels == 0) {
        return;
    }

    for (i = 0; i < frames; i++) {
        float mono = 0.0f;
        float diff;
        float low;
        for (c = 0; c < s->channels; c++) {
            mono += interleaved[i * s->channels + c];
        }
        mono /= (float)s->channels;

        s->sum_sq += (double)mono * (double)mono;

        diff = mono - s->prev_mono;
        s->sum_hf_sq += (double)diff * (double)diff;
        if ((mono >= 0.0f && s->prev_mono < 0.0f) ||
            (mono < 0.0f && s->prev_mono >= 0.0f)) {
            s->sum_zc += 1.0;
        }
        s->prev_mono = mono;

        low = s->lp_state + lp_alpha * (mono - s->lp_state);
        s->lp_state = low;
        s->sum_low_sq += (double)low * (double)low;

        s->win_sq += (double)mono * (double)mono;
        s->win_count++;
        if (s->win_count >= s->win_frames) {
            double rms = sqrt(s->win_sq / (double)s->win_count);
            if (s->total_windows > 0 && rms > s->prev_win_rms * 1.45 &&
                rms > 0.02) {
                s->onset_count++;
            }
            s->prev_win_rms = rms;
            s->win_sq = 0.0;
            s->win_count = 0;
            s->total_windows++;
        }
        s->total_frames++;
    }
}

void tc_mood_finish(const tc_mood_state *s, float integrated_lufs,
                    float *out_energy, float *out_brightness) {
    double dur_sec;
    double lufs_norm;
    double onset_rate;
    double onset_norm;
    double zc_rate;
    double hf_ratio;
    double low_ratio;
    float energy;
    float brightness;

    if (out_energy == NULL || out_brightness == NULL) {
        return;
    }
    if (s == NULL || s->total_frames == 0 || s->sum_sq <= 1e-12) {
        *out_energy = -1.0f;
        *out_brightness = 0.0f;
        return;
    }

    dur_sec = (double)s->total_frames / (double)s->sample_rate;
    if (dur_sec <= 0.0) dur_sec = 0.001;

    /* Loudness: -30 LUFS -> -1, -6 LUFS -> +1. */
    lufs_norm = ((double)integrated_lufs + 18.0) / 12.0;

    /* Onset density / tempo proxy: 0..6 onsets/sec -> -1..+1. */
    onset_rate = (double)s->onset_count / dur_sec;
    onset_norm = (onset_rate / 3.0) - 1.0;

    /* High-frequency energy and zero-crossing rate (spectral brightness proxy). */
    hf_ratio = sqrt(s->sum_hf_sq / s->sum_sq);
    zc_rate = s->sum_zc / dur_sec;
    low_ratio = sqrt(s->sum_low_sq / s->sum_sq);

    energy = (float)(0.6 * lufs_norm + 0.4 * onset_norm);
    brightness = (float)(0.5 * ((hf_ratio * 2.0) - 1.0) +
                         0.3 * ((zc_rate / 2500.0) - 1.0) -
                         0.2 * ((low_ratio * 2.0) - 1.0));

    *out_energy = clampf(energy, -1.0f, 1.0f);
    *out_brightness = clampf(brightness, -1.0f, 1.0f);
}
