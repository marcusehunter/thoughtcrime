/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#ifndef TC_PLAYBACK_H
#define TC_PLAYBACK_H
#include "common/tc_config.h"
#include "common/tc_library.h"
#include "common/tc_smart.h"
#include "daemon/tc_audio_engine.h"
#include "daemon/tc_protocol.h"
#include "daemon/tc_state.h"

#define TC_HISTORY_MAX 64 /* tracks PREV can step back through */

typedef struct tc_playback {
    tc_audio_engine engine;
    tc_audio_device *device;
    int headless;
    tc_player_state state;
    tc_config config;
    tc_library library;
    int has_library;
    int initialized;
    tc_smart_ctx smart;
    tc_track_meta_lite *meta;
    int has_smart;
    tc_ev_source source, prepared_source;
    char event_path[1280];
    uint32_t prepared_idx;
    uint32_t opened_idx;
    uint64_t transitions;
    uint64_t position_frames;
    uint64_t random_state; uint32_t history[TC_HISTORY_MAX]; uint32_t history_count; uint32_t chosen_idx; tc_ev_source chosen_source; int chosen; tc_why_info prepared_why, why; int has_why;
    char dir[1024];
    char state_path[1280];
} tc_playback;

void tc_playback_free_smart(tc_playback *p);
void tc_playback_refresh_preferences(tc_playback *p);
void tc_playback_record_end(tc_playback *p, tc_end_reason reason);
int tc_playback_load_library(tc_playback *p);
int tc_playback_open_track(tc_playback *p);
int tc_playback_next_track(void *userdata, tc_track_spec *spec);
tc_status tc_playback_init(tc_playback *p, const tc_config *cfg,
                           const char *dir, const char *state_path, int headless);
void tc_playback_close(tc_playback *p);
/* Apply a successfully dispatched protocol command to the audio engine. */
void tc_playback_apply(tc_playback *p, const tc_player_state *before,
                       const char *line, tc_proto_result *result);
/* Feed the device. Returns 1 when playback state or the track changes. */
int tc_playback_tick(tc_playback *p);
#endif
