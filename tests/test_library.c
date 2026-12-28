/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "common/tc_library.h"
#include "common/tc_text.h"
#include "platform/tc_platform.h"
#include "scan/tc_audio_scan.h"
#include "scan/tc_id3.h"
#include "scan/tc_mood.h"
#include "scan/tc_scanner.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond, msg)                                                 \
    do {                                                                 \
        if (!(cond)) {                                                   \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, msg);\
            failures++;                                                  \
        }                                                                \
    } while (0)

static void write_u16_le(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static void write_u32_le(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

/* Generates a valid 16-bit PCM mono sine WAV file at sr Hz. */
static int write_test_wav(const char *path, uint32_t sr, uint32_t frames,
                          float freq, float amp, const char *title) {
    uint32_t data_bytes = frames * 2u;
    uint32_t list_bytes = 0u;
    uint32_t title_len = 0u;
    uint32_t title_pad = 0u;
    uint8_t hdr[44];
    FILE *fp;
    uint32_t i;

    if (title != NULL && title[0] != '\0') {
        title_len = (uint32_t)strlen(title) + 1u;
        title_pad = title_len & 1u;
        list_bytes = 12u + 8u + title_len + title_pad;
    }

    fp = fopen(path, "wb");
    if (fp == NULL) return 0;

    memcpy(hdr, "RIFF", 4);
    write_u32_le(hdr + 4, 36u + data_bytes + list_bytes);
    memcpy(hdr + 8, "WAVEfmt ", 8);
    write_u32_le(hdr + 16, 16u);
    write_u16_le(hdr + 20, 1u); /* PCM */
    write_u16_le(hdr + 22, 1u); /* mono */
    write_u32_le(hdr + 24, sr);
    write_u32_le(hdr + 28, sr * 2u);
    write_u16_le(hdr + 32, 2u);
    write_u16_le(hdr + 34, 16u);
    memcpy(hdr + 36, "data", 4);
    write_u32_le(hdr + 40, data_bytes);
    if (fwrite(hdr, 1, 44, fp) != 44) {
        fclose(fp);
        return 0;
    }

    for (i = 0; i < frames; i++) {
        double t = (double)i / (double)sr;
        double s = (double)amp * sin(2.0 * 3.14159265358979323846 * freq * t);
        int16_t pcm = (int16_t)(s * 32767.0);
        uint8_t b[2];
        write_u16_le(b, (uint16_t)pcm);
        if (fwrite(b, 1, 2, fp) != 2) {
            fclose(fp);
            return 0;
        }
    }

    if (list_bytes > 0u) {
        uint8_t lhdr[20];
        memcpy(lhdr, "LIST", 4);
        write_u32_le(lhdr + 4, list_bytes - 8u);
        memcpy(lhdr + 8, "INFOINAM", 8);
        write_u32_le(lhdr + 16, title_len);
        (void)fwrite(lhdr, 1, 20, fp);
        (void)fwrite(title, 1, title_len, fp);
        if (title_pad) {
            uint8_t z = 0;
            (void)fwrite(&z, 1, 1, fp);
        }
    }

    return fclose(fp) == 0;
}

static int write_bytes(const char *path, const uint8_t *data, size_t n) {
    FILE *fp = fopen(path, "wb");
    if (fp == NULL) return 0;
    if (n > 0 && fwrite(data, 1, n, fp) != n) {
        fclose(fp);
        return 0;
    }
    return fclose(fp) == 0;
}

int test_library_all(void) {
    int failures = 0;
    char folded[128];
    tc_meta meta, meta2;
    tc_library lib;
    tc_track_rec tr;
    tc_mood_state mood;
    float e = 0.0f, br = 0.0f;
    uint8_t corrupt[16] = {0xDE, 0xAD, 0xBE, 0xEF, 1, 2, 3, 4, 5, 6, 7, 8, 9, 0, 1, 2};
    tc_scan_stats stats;

    /* 1. Search folding (ASCII + Latin-1 accents). */
    tc_search_fold("Caf\xC3\xA9 \xC3\x9C" "ber!", folded, sizeof(folded));
    CHECK(strcmp(folded, "cafe uber!") == 0, "search_fold accents");

    /* 2. Corrupt library buffer rejected. */
    CHECK(tc_library_open_buffer(corrupt, sizeof(corrupt), &lib) != TC_OK,
          "reject corrupt tclib");
    CHECK(tc_library_open_buffer(NULL, 0, &lib) == TC_ERR_INVALID,
          "reject NULL tclib");
    {
        float value = 0.0f;
        CHECK(!tc_parse_float_value("nan", &value), "reject non-finite tag values");
        CHECK(!tc_parse_float_value("1e1000", &value), "reject overflowing tag values");
    }

    /* 3. Opus R128 tag conversion (-23 LUFS -> -18 LUFS). */
    tc_meta_init(&meta);
    tc_meta_apply_kv(&meta, "R128_TRACK_GAIN", "-256"); /* -1.0 dB rel -23 -> +4.0 dB rel -18 */
    CHECK(meta.has_rg_track == 1, "R128 sets has_rg_track");
    CHECK(fabsf(meta.rg_track_gain_db - 4.0f) < 0.01f, "R128 +5dB shift");

    /* 4. Broken/truncated ID3v2 does not crash. */
    {
        uint8_t bad_id3[14] = {'I','D','3', 4, 0, 0, 0, 0, 0, 4, 'T','I','T','2'};
        size_t off = 0, end = 0;
        tc_meta_init(&meta);
        tc_id3_parse(bad_id3, sizeof(bad_id3), &meta, &off, &end);
        CHECK(off == 14 && end == 14, "truncated ID3v2 bounded");
    }

    /* 5. Mood bounds on silence vs loud signal. */
    tc_mood_init(&mood, 44100u, 1u);
    tc_mood_finish(&mood, -70.0f, &e, &br);
    CHECK(e == -1.0f && br == 0.0f, "silence mood");

    /* 6. End-to-end WAV scan, rename (same Track ID), rescan reuse, corrupt skip. */
    CHECK(tc_dir_ensure("./_tc_scan_tmp/music") == TC_OK, "mkdir music");
    CHECK(tc_dir_ensure("./_tc_scan_tmp/state") == TC_OK, "mkdir state");

    CHECK(write_test_wav("./_tc_scan_tmp/music/a.wav", 44100u, 22050u,
                         440.0f, 0.5f, "Signal Tone"), "write a.wav");
    CHECK(write_bytes("./_tc_scan_tmp/music/corrupt.flac", corrupt, sizeof(corrupt)), "write corrupt.flac");
    CHECK(write_bytes("./_tc_scan_tmp/music/corrupt.mp3", corrupt, sizeof(corrupt)), "write corrupt.mp3");
    CHECK(write_bytes("./_tc_scan_tmp/music/corrupt.ogg", corrupt, sizeof(corrupt)), "write corrupt.ogg");
    CHECK(write_bytes("./_tc_scan_tmp/music/corrupt.opus", corrupt, sizeof(corrupt)), "write corrupt.opus");

    CHECK(tc_scan_file("./_tc_scan_tmp/music/a.wav", &meta) == TC_OK, "scan a.wav");
    CHECK(strcmp(meta.title, "Signal Tone") == 0, "wav LIST/INAM title");
    CHECK(strcmp(meta.artist, "Unknown") == 0, "missing artist -> Unknown");
    CHECK(strcmp(meta.album, "Unknown") == 0, "missing album -> Unknown");
    CHECK(strcmp(meta.genre, "Unknown") == 0, "missing genre -> Unknown");
    CHECK(meta.has_rg_track == 1, "wav RG measured");
    CHECK(meta.mood_energy >= -1.0f && meta.mood_energy <= 1.0f, "mood energy in [-1,1]");
    CHECK(meta.mood_brightness >= -1.0f && meta.mood_brightness <= 1.0f, "mood brightness in [-1,1]");

    /* Rename file -> Track ID must stay identical. */
    CHECK(rename("./_tc_scan_tmp/music/a.wav", "./_tc_scan_tmp/music/renamed.wav") == 0, "rename wav");
    CHECK(tc_scan_file("./_tc_scan_tmp/music/renamed.wav", &meta2) == TC_OK, "scan renamed.wav");
    CHECK(meta2.track_id == meta.track_id && meta.track_id != 0, "rename preserves track_id");

    /* First directory scan -> publishes library-1.tclib. */
    CHECK(tc_scan_directory("./_tc_scan_tmp/music", "./_tc_scan_tmp/state", &stats) == TC_OK,
          "first dir scan");
    CHECK(stats.generation == 1u && stats.total_tracks == 1u, "gen1 1 valid track");
    CHECK(stats.scanned == 1u && stats.reused == 0u && stats.skipped_errors == 4u,
          "gen1 counts");

    /* Open library-1.tclib and verify record. */
    CHECK(tc_library_open_file("./_tc_scan_tmp/state/library-1.tclib", &lib) == TC_OK,
          "open library-1.tclib");
    CHECK(lib.track_count == 1u, "lib track_count == 1");
    CHECK(tc_library_get_track(&lib, 0, &tr) == TC_OK, "get track 0");
    CHECK(tr.track_id == meta.track_id, "stored track_id matches");
    CHECK(strstr(tc_library_str(&lib, tr.search_str), "signal tone") != NULL,
          "search_str lowercased");
    tc_library_close(&lib);

    /* Second scan -> reuses unchanged file and publishes library-2.tclib. */
    CHECK(tc_scan_directory("./_tc_scan_tmp/music", "./_tc_scan_tmp/state", &stats) == TC_OK,
          "second dir scan");
    CHECK(stats.generation == 2u && stats.total_tracks == 1u, "gen2 1 valid track");
    CHECK(stats.reused == 1u && stats.scanned == 0u, "gen2 reused unchanged");

    /* Cleanup temp files. */
    (void)remove("./_tc_scan_tmp/music/renamed.wav");
    (void)remove("./_tc_scan_tmp/music/corrupt.flac");
    (void)remove("./_tc_scan_tmp/music/corrupt.mp3");
    (void)remove("./_tc_scan_tmp/music/corrupt.ogg");
    (void)remove("./_tc_scan_tmp/music/corrupt.opus");
    (void)remove("./_tc_scan_tmp/music");
    (void)remove("./_tc_scan_tmp/state/library-1.tclib");
    (void)remove("./_tc_scan_tmp/state/library-2.tclib");
    (void)remove("./_tc_scan_tmp/state/current");
    (void)remove("./_tc_scan_tmp/state");
    (void)remove("./_tc_scan_tmp");

    return failures;
}
