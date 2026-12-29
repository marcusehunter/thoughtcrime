/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "daemon/tc_audio_engine.h"
#include "daemon/tc_playback.h"
#include "daemon/tc_ring.h"
#include "scan/tc_scanner.h"
#include "platform/tc_platform.h"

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

/* One protocol line, as the daemon executes it. */
static void run(tc_playback *p, const char *line, tc_proto_result *result) {
    tc_player_state before = p->state;
    tc_proto_handle(&p->state, line, NULL, NULL, result);
    tc_playback_apply(p, &before, line, result);
}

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

static int write_sine_wav_range(const char *path, uint32_t sr,
                                uint32_t start_frame, uint32_t frames,
                                float freq, float amp) {
    uint32_t data_bytes = frames * 4u; /* stereo int16 */
    uint8_t hdr[44];
    FILE *fp = fopen(path, "wb");
    uint32_t i;
    if (fp == NULL) return 0;

    memcpy(hdr, "RIFF", 4);
    write_u32_le(hdr + 4, 36u + data_bytes);
    memcpy(hdr + 8, "WAVEfmt ", 8);
    write_u32_le(hdr + 16, 16u);
    write_u16_le(hdr + 20, 1u);
    write_u16_le(hdr + 22, 2u);
    write_u32_le(hdr + 24, sr);
    write_u32_le(hdr + 28, sr * 4u);
    write_u16_le(hdr + 32, 4u);
    write_u16_le(hdr + 34, 16u);
    memcpy(hdr + 36, "data", 4);
    write_u32_le(hdr + 40, data_bytes);
    if (fwrite(hdr, 1, 44, fp) != 44) { fclose(fp); return 0; }

    for (i = 0; i < frames; i++) {
        double t = (double)(start_frame + i) / (double)sr;
        double s = (double)amp * sin(2.0 * 3.14159265358979323846 * freq * t);
        int16_t pcm = (int16_t)(s * 32767.0);
        uint8_t b[4];
        write_u16_le(b + 0, (uint16_t)pcm);
        write_u16_le(b + 2, (uint16_t)pcm);
        if (fwrite(b, 1, 4, fp) != 4) { fclose(fp); return 0; }
    }
    return fclose(fp) == 0;
}

typedef struct next_ctx {
    const char *path;
    int count;
    int max_count;
} next_ctx;

static int next_track_cb(void *userdata, tc_track_spec *out) {
    next_ctx *ctx = (next_ctx *)userdata;
    if (ctx->count >= ctx->max_count) return 0;
    memset(out, 0, sizeof(*out));
    snprintf(out->path, sizeof(out->path), "%s", ctx->path);
    ctx->count++;
    return 1;
}

int test_audio_engine_all(void) {
    int failures = 0;
    tc_ring r;
    float in[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    float out[8] = {0};
    tc_audio_engine eng;
    tc_track_spec spec;
    next_ctx nctx;

    /* 1. Lock-free ring buffer wrap-around. */
    CHECK(tc_ring_init(&r, 4, 2) == 1, "ring init");
    CHECK(tc_ring_write(&r, in, 4) == 4, "ring write 4");
    CHECK(tc_ring_avail_read(&r) == 4, "ring avail_read 4");
    CHECK(tc_ring_read(&r, out, 2) == 2, "ring read 2");
    CHECK(out[0] == 1 && out[3] == 4, "ring read values");
    CHECK(tc_ring_write(&r, in, 2) == 2, "ring wrap write 2");
    CHECK(tc_ring_avail_read(&r) == 4, "ring avail_read after wrap");
    tc_ring_reset(&r);
    CHECK(tc_ring_avail_read(&r) == 0, "ring reset empty");
    tc_ring_free(&r);

    /* 2. ReplayGain modes + preamp + clip prevention. */
    memset(&spec, 0, sizeof(spec));
    spec.rg_track_gain_db = -6.0f;
    spec.rg_track_peak = 0.8f;
    spec.rg_album_gain_db = 6.0f;
    spec.rg_album_peak = 0.8f;
    CHECK(fabsf(tc_engine_compute_gain(TC_RG_TRACK, 0.0f, 1, &spec) - 0.501f) < 0.01f,
          "RG track -6 dB");
    CHECK(fabsf(tc_engine_compute_gain(TC_RG_OFF, 0.0f, 1, &spec) - 1.0f) < 0.001f,
          "RG off");
    CHECK(fabsf(tc_engine_compute_gain(TC_RG_ALBUM, 0.0f, 1, &spec) - 1.25f) < 0.01f,
          "RG album +6 dB clipped by peak 0.8");

    /* 3. Split sine wave gapless join (lossless WAV: 0 added/lost samples). */
    CHECK(tc_dir_ensure("./_tc_audio_tmp") == TC_OK, "mkdir audio tmp");
    {
        const char *p1 = "./_tc_audio_tmp/part1.wav";
        const char *p2 = "./_tc_audio_tmp/part2.wav";
        const uint32_t sr = 48000u;
        const uint32_t half = 24000u;
        const uint32_t total = half * 2u;
        float *joined = (float *)calloc((size_t)total * 2u, sizeof(float));
        uint32_t got_total = 0;
        uint32_t i;
        float max_err = 0.0f;

        CHECK(write_sine_wav_range(p1, sr, 0, half, 440.0f, 0.5f), "write part1");
        CHECK(write_sine_wav_range(p2, sr, half, half, 440.0f, 0.5f), "write part2");

        CHECK(tc_engine_init(&eng, sr, 2u, 1000u) == TC_OK, "engine init 1000ms");
        nctx.path = p2;
        nctx.count = 0;
        nctx.max_count = 1;
        tc_engine_set_next_callback(&eng, next_track_cb, &nctx);

        memset(&spec, 0, sizeof(spec));
        snprintf(spec.path, sizeof(spec.path), "%s", p1);
        CHECK(tc_engine_play_track(&eng, &spec) == TC_OK, "play part1");

        while (got_total < total) {
            float block[512 * 2];
            size_t chunk = (total - got_total < 512u) ? (total - got_total) : 512u;
            (void)tc_engine_pump(&eng, 2048u);
            tc_engine_render_callback(&eng, block, chunk);
            memcpy(joined + (size_t)got_total * 2u, block, chunk * 2u * sizeof(float));
            got_total += (uint32_t)chunk;
        }

        CHECK(eng.transition_count == 1u, "exact 1 gapless transition");
        CHECK(atomic_load(&eng.underruns) == 0u, "gapless 0 underruns");
        for (i = 0; i < total; i++) {
            double t = (double)i / (double)sr;
            float expect = (float)(0.5 * sin(2.0 * 3.14159265358979323846 * 440.0 * t));
            float err = fabsf(joined[i * 2u] - expect);
            if (err > max_err) max_err = err;
        }
        CHECK(max_err < 0.0002f, "split sine joins seamlessly (0 added/lost samples)");

        /* 4. Post-buffer volume and 10 ms fade-out check. */
        tc_engine_set_volume(&eng, 0.5f);
        CHECK(tc_engine_seek_frame(&eng, 0) == TC_OK, "seek frame 0");
        (void)tc_engine_pump(&eng, 4096u);
        {
            float block[512 * 2];
            tc_engine_render_callback(&eng, block, 512u);
            float peak = 0.0f;
            for (i = 0; i < 512u * 2u; i++) {
                float v = fabsf(block[i]);
                if (v > peak) peak = v;
            }
            CHECK(peak <= 0.26f, "volume applied after ring buffer");

            tc_engine_request_fade_out(&eng);
            tc_engine_render_callback(&eng, block, 512u);
            CHECK(fabsf(block[511u * 2u]) < 0.01f, "10 ms fade-out reaches silence");
        }

        free(joined);
        tc_engine_free(&eng);
        /* Exercise the daemon's protocol-to-audio integration with a virtual device. */
        {
            tc_playback playback;
            tc_config config;
            tc_scan_stats stats;
            tc_player_state before;
            tc_proto_result result;
            const char *dir = "./_tc_playback_tmp";
            CHECK(tc_dir_ensure(dir) == TC_OK, "create playback state directory");
            CHECK(tc_scan_directory("./_tc_audio_tmp", dir, &stats) == TC_OK,
                  "scan playback fixtures");
            tc_config_defaults(&config);
            if (tc_playback_init(&playback, &config, dir, "./_tc_playback_tmp/state", 1) == TC_OK) {
                tc_state_defaults(&playback.state);
                before = playback.state;
                tc_proto_handle(&playback.state, "PLAY\t0", NULL, NULL, &result);
                tc_playback_apply(&playback, &before, "PLAY\t0", &result);
                CHECK(strcmp(result.reply, "OK\n") == 0 && playback.device != NULL,
                      "play through virtual device");
                before = playback.state;
                tc_proto_handle(&playback.state, "PAUSE", NULL, NULL, &result);
                tc_playback_apply(&playback, &before, "PAUSE", &result);
                before = playback.state;
                tc_proto_handle(&playback.state, "NEXT", NULL, NULL, &result);
                tc_playback_apply(&playback, &before, "NEXT", &result);
                before = playback.state;
                tc_proto_handle(&playback.state, "PLAY", NULL, NULL, &result);
                tc_playback_apply(&playback, &before, "PLAY", &result);
                CHECK(playback.opened_idx == 1 && playback.state.play_state == TC_PLAY_PLAYING,
                      "resume after selecting next track");
                before = playback.state;
                tc_proto_handle(&playback.state, "SEEK\t100", NULL, NULL, &result);
                tc_playback_apply(&playback, &before, "SEEK\t100", &result);
                CHECK(strcmp(result.reply, "OK\t100\n") == 0, "seek through virtual device");
                CHECK(atomic_load(&playback.engine.rendered_frames) - playback.position_frames >=
                      playback.engine.out_rate / 10u, "position continues from the seek");
                before = playback.state;
                tc_proto_handle(&playback.state, "STOP", NULL, NULL, &result);
                tc_playback_apply(&playback, &before, "STOP", &result);
                CHECK(playback.device == NULL, "stop virtual device");

                /* NEXT and PREV follow the play order, not index +/- 1. */
                run(&playback, "SHUFFLE\toff", &result);
                run(&playback, "PLAY\t0", &result);
                run(&playback, "NEXT", &result);
                CHECK(strcmp(result.reply, "OK\t1\n") == 0, "next in order");
                run(&playback, "NEXT", &result);
                CHECK(strncmp(result.reply, "ERR\tNOT_FOUND", 13) == 0 &&
                      playback.state.current_idx == 1, "next at end without repeat");
                run(&playback, "PREV", &result);
                CHECK(strcmp(result.reply, "OK\t0\n") == 0, "previous from history");
                run(&playback, "SHUFFLE\tsmart", &result);
                run(&playback, "NEXT", &result);
                CHECK(playback.state.current_idx != 0 &&
                      (playback.source == TC_SRC_SMART ||
                       playback.source == TC_SRC_CONTROL), "next uses smart shuffle");
                run(&playback, "WHY", &result);
                CHECK(strstr(result.reply, "weight\t") != NULL, "why has factors");
                run(&playback, "TOP\t0", &result);
                CHECK(strncmp(result.reply, "OK\nblock\t0\n", 11) == 0, "top block");
                run(&playback, "TOP", &result);
                CHECK(strncmp(result.reply, "OK\nblock\t", 9) == 0, "top now");
                run(&playback, "TOP\t12", &result);
                CHECK(strncmp(result.reply, "ERR\tBAD_ARG", 11) == 0, "top bad block");
                run(&playback, "PREV", &result);
                CHECK(strcmp(result.reply, "OK\t0\n") == 0, "previous after shuffle");
                run(&playback, "SHUFFLE\talbum", &result);
                run(&playback, "NEXT", &result);
                CHECK(strcmp(result.reply, "OK\t1\n") == 0, "album shuffle continues the album");
                tc_playback_close(&playback);
            } else {
                CHECK(0, "initialize playback");
            }
            (void)remove("./_tc_playback_tmp/current");
            (void)remove("./_tc_playback_tmp/events.log");
            (void)remove("./_tc_playback_tmp/library-1.tclib");
            (void)remove(dir);
        }
        (void)remove(p1);
        (void)remove(p2);
    }

    /* 5. 30-minute continuous playback simulation (0 underruns). */
    {
        const uint32_t sr = 48000u;
        const uint64_t target_frames = (uint64_t)sr * 1800ULL; /* 30 minutes */
        uint64_t rendered = 0;
        const size_t step = 4096u;
        float block[4096 * 2];
        const char *loop_wav = "./_tc_audio_tmp/loop.wav";
        /* 0.5s sine WAV looped cleanly in memory/engine */
        CHECK(write_sine_wav_range(loop_wav, sr, 0, 24000u, 220.0f, 0.4f), "write loop.wav");

        CHECK(tc_engine_init(&eng, sr, 2u, 1000u) == TC_OK, "engine init 30min");
        nctx.path = loop_wav;
        nctx.count = 0;
        nctx.max_count = 10000;
        tc_engine_set_next_callback(&eng, next_track_cb, &nctx);
        memset(&spec, 0, sizeof(spec));
        snprintf(spec.path, sizeof(spec.path), "%s", loop_wav);
        CHECK(tc_engine_play_track(&eng, &spec) == TC_OK, "play loop.wav");

        /* Pre-fill ring buffer before starting playback. */
        (void)tc_engine_pump(&eng, 48000u);
        while (rendered < target_frames) {
            (void)tc_engine_pump(&eng, step * 2u);
            tc_engine_render_callback(&eng, block, step);
            rendered += step;
        }
        CHECK(atomic_load(&eng.underruns) == 0u, "30 min playback 0 underruns");
        tc_engine_free(&eng);
        (void)remove(loop_wav);
    }

    (void)remove("./_tc_audio_tmp");
    return failures;
}
