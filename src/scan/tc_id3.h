/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#ifndef TC_ID3_H
#define TC_ID3_H

/*
 * Safe, bounds-checked ID3v1/ID3v2 tag reader and ReplayGain/metadata bag.
 * Pure ISO C11; treats all input bytes as untrusted.
 */

#include <stddef.h>
#include <stdint.h>

#define TC_META_STR_CAP 256

typedef struct tc_meta {
    uint8_t format;
    char title[TC_META_STR_CAP];
    char artist[TC_META_STR_CAP];
    char album_artist[TC_META_STR_CAP];
    char album[TC_META_STR_CAP];
    char genre[TC_META_STR_CAP];
    uint16_t disc_num;
    uint16_t track_num;
    uint16_t year;
    uint32_t duration_ms;
    uint32_t sample_rate;
    uint32_t channels;

    int has_rg_track;
    float rg_track_gain_db;
    float rg_track_peak;
    int has_rg_album;
    float rg_album_gain_db;
    float rg_album_peak;
    int rg_from_tag;

    float mood_energy;
    float mood_brightness;
    uint64_t track_id;
} tc_meta;

void tc_meta_init(tc_meta *m);
void tc_meta_apply_defaults(tc_meta *m);
int tc_parse_db_value(const char *s, float *out_db);
int tc_parse_float_value(const char *s, float *out_val);
int tc_parse_num_pair(const char *s, uint16_t *out_num);
void tc_meta_apply_kv(tc_meta *m, const char *key, const char *val);

/*
 * Parses ID3v2 header at data[0..] (sets *out_audio_off to skip ID3v2 tag)
 * and ID3v1 footer at end of buffer (sets *out_audio_end).
 */
void tc_id3_parse(const uint8_t *data, size_t size, tc_meta *meta,
                  size_t *out_audio_off, size_t *out_audio_end);

#endif /* TC_ID3_H */
