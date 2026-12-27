/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#ifndef TC_DECODER_H
#define TC_DECODER_H

/*
 * Unified audio decoder interface behind one contract.
 * Supports FLAC, MP3 (with Xing/LAME encoder delay & padding trimming),
 * Ogg Vorbis (end trim), Opus (pre-skip & end trim via opusfile), and WAV.
 * Pure ISO C11 interface; zero global state.
 */

#include "platform/tc_platform.h"

#include <stddef.h>
#include <stdint.h>

typedef struct tc_decoder {
    uint8_t format;
    uint32_t sample_rate;
    uint32_t channels;
    uint64_t total_frames;    /* trimmed playable frames (0 if unknown) */
    uint64_t cursor_frame;    /* trimmed frames emitted so far */
    uint32_t trim_delay;      /* leading samples trimmed (MP3 LAME / Opus) */
    uint32_t trim_padding;    /* trailing samples trimmed (MP3 LAME) */
    void *impl;
    uint8_t *file_buf;        /* optional heap buffer when mmap unsupported */
    tc_mmap map;
    int owns_mmap;
} tc_decoder;

tc_status tc_decoder_open(tc_decoder *dec, const char *path);
void tc_decoder_close(tc_decoder *dec);

/*
 * Reads up to max_frames interleaved float32 PCM frames.
 * Returns number of frames read (0 on EOF or error).
 */
size_t tc_decoder_read_f32(tc_decoder *dec, float *out, size_t max_frames);

/* Seeks to a trimmed PCM frame offset. */
tc_status tc_decoder_seek_frame(tc_decoder *dec, uint64_t frame);

#endif /* TC_DECODER_H */
