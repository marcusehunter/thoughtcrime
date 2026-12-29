/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "common/tc_config.h"
#include "daemon/tc_audio_engine.h"
#include "daemon/tc_protocol.h"
#include "daemon/tc_state.h"
#include "platform/tc_platform.h"

#include <stdio.h>
#include <string.h>

#define CHECK(cond, msg)                                                 \
    do {                                                                 \
        if (!(cond)) {                                                   \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, msg);\
            failures++;                                                  \
        }                                                                \
    } while (0)

static uint32_t stub_reload(void *ud) {
    (void)ud;
    return 0u;
}

int test_protocol_all(void) {
    int failures = 0;
    tc_player_state s, s2;
    tc_proto_result res;
    tc_config cfg;
    uint32_t warns = 0;

    tc_state_defaults(&s);

    /* Drive every command in docs/API.md. */
    tc_proto_handle(&s, "HELLO\t1", stub_reload, NULL, &res);
    CHECK(strncmp(res.reply, "OK\t1\tmoth\t", strlen("OK\t1\tmoth\t")) == 0, "HELLO 1");
    tc_proto_handle(&s, "HELLO\t99", stub_reload, NULL, &res);
    CHECK(strncmp(res.reply, "ERR\tBAD_VERSION", 15) == 0, "HELLO bad ver");

    tc_proto_handle(&s, "SUBSCRIBE", stub_reload, NULL, &res);
    CHECK(strcmp(res.reply, "OK\n") == 0 && res.subscribe == 1, "SUBSCRIBE");

    tc_proto_handle(&s, "PLAY\t3", stub_reload, NULL, &res);
    CHECK(strcmp(res.reply, "OK\n") == 0 && s.play_state == TC_PLAY_PLAYING && s.current_idx == 3, "PLAY 3");
    tc_proto_handle(&s, "PAUSE", stub_reload, NULL, &res);
    CHECK(s.play_state == TC_PLAY_PAUSED, "PAUSE");
    tc_proto_handle(&s, "TOGGLE", stub_reload, NULL, &res);
    CHECK(s.play_state == TC_PLAY_PLAYING, "TOGGLE -> playing");
    tc_proto_handle(&s, "STOP", stub_reload, NULL, &res);
    CHECK(s.play_state == TC_PLAY_STOPPED, "STOP");
    tc_proto_handle(&s, "SEEK\t12345", stub_reload, NULL, &res);
    CHECK(s.pos_ms == 12345u, "SEEK");
    tc_proto_handle(&s, "VOLUME\t42", stub_reload, NULL, &res);
    CHECK(s.volume == 42 && strstr(res.event, "EV\tVOLUME\t42") != NULL, "VOLUME 42");
    tc_proto_handle(&s, "VOLUME\t999", stub_reload, NULL, &res);
    CHECK(strncmp(res.reply, "ERR\tBAD_ARG", 11) == 0, "VOLUME bad");
    tc_proto_handle(&s, "SHUFFLE\talbum", stub_reload, NULL, &res);
    CHECK(s.shuffle == TC_SHUFFLE_ALBUM, "SHUFFLE album");
    tc_proto_handle(&s, "REPEAT\tall", stub_reload, NULL, &res);
    CHECK(s.repeat == TC_REPEAT_ALL, "REPEAT all");
    tc_proto_handle(&s, "QUEUE\tadd\t7", stub_reload, NULL, &res);
    CHECK(s.queue_count == 1u, "QUEUE add");
    tc_proto_handle(&s, "QUEUE\tadd\t11", stub_reload, NULL, &res);
    tc_proto_handle(&s, "QUEUE\tadd\t19", stub_reload, NULL, &res);
    CHECK(s.queue_count == 3u, "QUEUE add 3");
    tc_proto_handle(&s, "QUEUE\tremove\t1", stub_reload, NULL, &res);
    CHECK(strncmp(res.reply, "OK\t2", 4) == 0 && s.queue_count == 2u &&
          s.queue[0] == 7u && s.queue[1] == 19u && res.state_dirty == 1,
          "QUEUE remove middle");
    tc_proto_handle(&s, "QUEUE\tremove\t5", stub_reload, NULL, &res);
    CHECK(strncmp(res.reply, "ERR\tBAD_ARG", 11) == 0 && s.queue_count == 2u,
          "QUEUE remove out of range");
    tc_proto_handle(&s, "QUEUE\tremove\t1", stub_reload, NULL, &res);
    CHECK(strncmp(res.reply, "OK\t1", 4) == 0 && s.queue_count == 1u &&
          s.queue[0] == 7u, "QUEUE remove last");
    tc_proto_handle(&s, "QUEUE\tlist", stub_reload, NULL, &res);
    CHECK(strstr(res.reply, "7\n.\n") != NULL, "QUEUE list terminator");
    tc_proto_handle(&s, "NEXT", stub_reload, NULL, &res);
    CHECK(s.current_idx == 7u && s.queue_count == 0u, "NEXT pops queue");
    tc_proto_handle(&s, "QUEUE\tremove\t0", stub_reload, NULL, &res);
    CHECK(strncmp(res.reply, "ERR\tBAD_ARG", 11) == 0, "QUEUE remove empty");
    tc_proto_handle(&s, "PREV", stub_reload, NULL, &res);
    CHECK(s.current_idx == 6u, "PREV");
    tc_proto_handle(&s, "QUEUE\tclear", stub_reload, NULL, &res);
    CHECK(s.queue_count == 0u, "QUEUE clear");
    tc_proto_handle(&s, "RATE\t100\t5", stub_reload, NULL, &res);
    CHECK(s.rating_count == 1u && s.ratings[0].stars == 5, "RATE");
    tc_proto_handle(&s, "BLOCK\tartist\t42\ttoday", stub_reload, NULL, &res);
    CHECK(s.block_count == 1u, "BLOCK");
    tc_proto_handle(&s, "UNBLOCK\tartist\t42", stub_reload, NULL, &res);
    CHECK(s.block_count == 0u, "UNBLOCK");
    tc_proto_handle(&s, "MOOD\t0.5\t-0.5", stub_reload, NULL, &res);
    CHECK(s.mood_set == 1, "MOOD");
    tc_proto_handle(&s, "LIFT\tlift", stub_reload, NULL, &res);
    CHECK(s.lift_mode == 1, "LIFT lift");
    tc_proto_handle(&s, "FOCUS\t3.5", stub_reload, NULL, &res);
    CHECK(s.focus > 3.4f && s.focus < 3.6f, "FOCUS");
    tc_proto_handle(&s, "FOCUS\tnan", stub_reload, NULL, &res);
    CHECK(strncmp(res.reply, "ERR", 3) == 0 && s.focus > 3.4f, "reject NaN");
    tc_proto_handle(&s, "PLAY\t4294967296", stub_reload, NULL, &res);
    CHECK(strncmp(res.reply, "ERR", 3) == 0, "reject index overflow");
    tc_proto_handle(&s, "SEEK\t18446744073709551616", stub_reload, NULL, &res);
    CHECK(strncmp(res.reply, "ERR", 3) == 0, "reject integer overflow");
    tc_proto_handle(&s, "PRIVATE\ton", stub_reload, NULL, &res);
    CHECK(s.private_mode == 1, "PRIVATE on");
    tc_proto_handle(&s, "TOP", stub_reload, NULL, &res);
    CHECK(strcmp(res.reply, "OK\n.\n") == 0, "TOP");
    tc_proto_handle(&s, "WHY", stub_reload, NULL, &res);
    CHECK(strstr(res.reply, ".\n") != NULL, "WHY");
    tc_proto_handle(&s, "RELOAD", stub_reload, NULL, &res);
    CHECK(res.reload == 1, "RELOAD");
    tc_proto_handle(&s, "STATUS", stub_reload, NULL, &res);
    CHECK(strncmp(res.reply, "OK\t", 3) == 0, "STATUS");
    tc_proto_handle(&s, "QUIT", stub_reload, NULL, &res);
    CHECK(res.quit == 1, "QUIT");

    /* Malformed input checks. */
    tc_proto_handle(&s, "", stub_reload, NULL, &res);
    CHECK(strncmp(res.reply, "ERR\t", 4) == 0, "empty line error");
    tc_proto_handle(&s, "BOGUS\t1\t2", stub_reload, NULL, &res);
    CHECK(strncmp(res.reply, "ERR\tBAD_CMD", 11) == 0, "unknown cmd error");

    /* State atomic persistence round-trip. */
    tc_proto_handle(&s, "QUEUE\tadd\t5", stub_reload, NULL, &res);
    tc_proto_handle(&s, "QUEUE\tadd\t12", stub_reload, NULL, &res);
    tc_proto_handle(&s, "BLOCK\tartist\t42\ttoday", stub_reload, NULL, &res);
    tc_proto_handle(&s, "BLOCK\tgenre\t77\tnever", stub_reload, NULL, &res);
    CHECK(s.block_count == 2 && s.blocks[0].expires_at > 0 &&
          s.blocks[1].expires_at == 0, "temporary and permanent blocks");
    CHECK(tc_dir_ensure("./_tc_proto_tmp") == TC_OK, "mkdir proto tmp");
    CHECK(tc_state_save_atomic(&s, "./_tc_proto_tmp/state") == TC_OK, "state save");
    tc_state_defaults(&s2);
    CHECK(tc_state_load(&s2, "./_tc_proto_tmp/state") == TC_OK, "state load");
    CHECK(s2.volume == 42 && s2.shuffle == TC_SHUFFLE_ALBUM &&
          s2.repeat == TC_REPEAT_ALL && s2.private_mode == 1 &&
          s2.lift_mode == 1, "state restored accurately");
    CHECK(s2.queue_count == 2 && s2.queue[0] == 5u && s2.queue[1] == 12u,
          "queue restored");
    CHECK(s2.mood_set == 1 && s2.mood_energy > 0.49f && s2.mood_energy < 0.51f &&
          s2.mood_brightness < -0.49f && s2.mood_brightness > -0.51f &&
          s2.mood_at == s.mood_at, "mood restored");
    CHECK(s2.rating_count == 1 && s2.ratings[0].track_id == 100 &&
          s2.ratings[0].stars == 5 && s2.block_count == 2,
          "ratings and blocks restored");
    CHECK(tc_state_prune_blocks(&s2, s.mood_at + TC_MOOD_SECONDS) == 1 &&
          s2.mood_set == 0, "mood expires after two hours");
    CHECK(tc_state_prune_blocks(&s2, s.blocks[0].expires_at) == 1 &&
          s2.block_count == 1 && s2.blocks[0].id == 77,
          "temporary blocks expire and permanent blocks remain");

    /* Config absent -> OK with defaults; bad lines reported. */
    tc_config_defaults(&cfg);
    CHECK(tc_config_load_moth(&cfg, "./_tc_proto_tmp/absent.conf", NULL, NULL, &warns) == TC_OK &&
          warns == 0u, "absent moth.conf OK");
    {
        FILE *fp = fopen("./_tc_proto_tmp/bad.conf", "w");
        CHECK(fp != NULL, "write bad.conf");
        if (fp != NULL) {
            fputs("[audio]\nbad line\noutput_rate = 99\n", fp);
            fclose(fp);
        }
        CHECK(tc_config_load_moth(&cfg, "./_tc_proto_tmp/bad.conf", NULL, NULL, &warns) == TC_OK &&
              warns == 2u, "bad.conf reports 2 warnings");
    }

    /* Virtual audio device test via miniaudio null backend. */
    {
        tc_audio_engine eng;
        tc_audio_device *dev = NULL;
        CHECK(tc_engine_init(&eng, 48000u, 2u, 250u) == TC_OK, "eng init for null dev");
        if (tc_audio_device_start_null(&eng, &dev) == TC_OK && dev != NULL) {
            /* Spin briefly waiting for real miniaudio null audio thread callback. */
            uint64_t t0 = 0, t1 = 0;
            (void)tc_monotonic_ns(&t0);
            while (atomic_load(&eng.rendered_frames) == 0u) {
                (void)tc_monotonic_ns(&t1);
                if (t1 - t0 > 500000000ULL) break; /* 500 ms cap */
            }
            CHECK(atomic_load(&eng.rendered_frames) > 0u,
                  "miniaudio null virtual device invoked render callback");
            tc_audio_device_stop(dev);
        } else {
            fprintf(stderr, "NOTE: miniaudio null device unavailable\n");
        }
        tc_engine_free(&eng);
    }

    (void)remove("./_tc_proto_tmp/state");
    (void)remove("./_tc_proto_tmp/bad.conf");
    (void)remove("./_tc_proto_tmp");
    return failures;
}
