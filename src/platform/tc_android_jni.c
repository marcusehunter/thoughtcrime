/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include <jni.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common/tc_config.h"
#include "common/tc_library.h"
#include "common/tc_smart.h"
#include "daemon/tc_audio_engine.h"
#include "daemon/tc_playback.h"
#include "daemon/tc_protocol.h"
#include "scan/tc_scanner.h"

/* The service worker owns the player. Scans use separate local state. */
static tc_playback player;
static JavaVM *vm;
static pthread_mutex_t bridge_lock = PTHREAD_MUTEX_INITIALIZER;
static jclass service_class;
static jmethodID post_method;

JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM *jvm, void *reserved) {
    (void)reserved;
    vm = jvm;
    return JNI_VERSION_1_6;
}

static void load_config(tc_playback *p) {
    char path[1280];
    uint32_t warnings;
    tc_config_defaults(&p->config);
    if (snprintf(path, sizeof(path), "%s/../config/moth.conf", p->dir) < (int)sizeof(path))
        (void)tc_config_load_moth(&p->config, path, NULL, NULL, &warnings);
    if (snprintf(path, sizeof(path), "%s/../config/moods.conf", p->dir) < (int)sizeof(path))
        (void)tc_config_load_moods(&p->config, path, NULL, NULL, &warnings);
}

JNIEXPORT jboolean JNICALL
Java_org_thoughtcrime_player_NativeCore_create(JNIEnv *env, jclass cls, jstring dir) {
    const char *path;
    (void)cls;
    if (player.initialized || dir == NULL) return JNI_FALSE;
    path = (*env)->GetStringUTFChars(env, dir, NULL);
    if (path == NULL) return JNI_FALSE;
    memset(&player, 0, sizeof(player));
    if (strlen(path) >= sizeof(player.dir)) {
        (*env)->ReleaseStringUTFChars(env, dir, path);
        return JNI_FALSE;
    }
    memcpy(player.dir, path, strlen(path) + 1);
    (*env)->ReleaseStringUTFChars(env, dir, path);
    load_config(&player);
    if (tc_dir_ensure(player.dir) != TC_OK ||
        snprintf(player.state_path, sizeof(player.state_path), "%s/state", player.dir) >=
            (int)sizeof(player.state_path) ||
        tc_engine_init(&player.engine, player.config.output_rate, 2, player.config.ring_ms) != TC_OK) return JNI_FALSE;
    {
        jclass local = (*env)->FindClass(env, "org/thoughtcrime/player/PlaybackService");
        if (local != NULL) {
            pthread_mutex_lock(&bridge_lock);
            service_class = (jclass)(*env)->NewGlobalRef(env, local);
            if (service_class != NULL)
                post_method = (*env)->GetStaticMethodID(env, service_class, "postFromNative", "(Ljava/lang/String;)V");
            pthread_mutex_unlock(&bridge_lock);
            (*env)->DeleteLocalRef(env, local);
        }
    }
    player.initialized = 1;
    {
        int64_t now = 0;
        (void)tc_wall_time_sec(&now);
        player.random_state = (uint64_t)now | 1u;
    }
    snprintf(player.event_path, sizeof(player.event_path), "%s/events.log", player.dir);
    tc_engine_set_rg(&player.engine, (tc_rg_mode)player.config.rg_mode,
                     player.config.preamp_db, player.config.clip_prevent);
    tc_state_defaults(&player.state);
    player.state.shuffle = (tc_shuffle_mode)player.config.default_shuffle;
    player.state.focus = player.config.focus;
    (void)tc_state_load(&player.state, player.state_path);
    player.state.play_state = TC_PLAY_STOPPED;
    (void)tc_playback_load_library(&player);
    tc_engine_set_next_callback(&player.engine, tc_playback_next_track, &player);
    return JNI_TRUE;
}

JNIEXPORT void JNICALL
Java_org_thoughtcrime_player_NativeCore_destroy(JNIEnv *env, jclass cls) {
    (void)env; (void)cls;
    if (!player.initialized) return;
    pthread_mutex_lock(&bridge_lock);
    if (service_class != NULL) (*env)->DeleteGlobalRef(env, service_class);
    service_class = NULL;
    post_method = NULL;
    pthread_mutex_unlock(&bridge_lock);
    (void)tc_state_save_atomic(&player.state, player.state_path);
    tc_engine_free(&player.engine);
    tc_playback_free_smart(&player);
    if (player.has_library) tc_library_close(&player.library);
    memset(&player, 0, sizeof(player));
}

JNIEXPORT jstring JNICALL
Java_org_thoughtcrime_player_NativeCore_command(JNIEnv *env, jclass cls, jstring command) {
    const char *line;
    tc_proto_result result;
    tc_player_state before;
    (void)cls;
    if (!player.initialized || command == NULL) return (*env)->NewStringUTF(env, "ERR");
    line = (*env)->GetStringUTFChars(env, command, NULL);
    if (line == NULL) return NULL;
    if (!strcmp(line, "RELOAD")) {
        tc_engine_set_paused(&player.engine, 1);
        player.state.play_state = TC_PLAY_STOPPED;
        player.state.current_idx = 0;
        player.state.pos_ms = 0;
        load_config(&player);
        tc_engine_set_rg(&player.engine, (tc_rg_mode)player.config.rg_mode,
                         player.config.preamp_db, player.config.clip_prevent);
        (void)tc_playback_load_library(&player);
        (*env)->ReleaseStringUTFChars(env, command, line);
        return (*env)->NewStringUTF(env, "OK");
    }
    before = player.state;
    tc_proto_handle(&player.state, line, NULL, NULL, &result);
    if (!strncmp(result.reply, "OK", 2)) {
        int changed = before.current_idx != player.state.current_idx ||
                      !strncmp(line, "PLAY\t", 5);
        if (player.state.play_state == TC_PLAY_PLAYING &&
            (before.play_state == TC_PLAY_STOPPED || !player.engine.cur_open || changed)) {
            if (!tc_playback_open_track(&player)) {
                player.state = before;
                snprintf(result.reply, sizeof(result.reply), "ERR\tNOT_FOUND\tNo playable track\n");
            }
        } else if (player.state.play_state != TC_PLAY_PLAYING) {
            tc_engine_set_paused(&player.engine, 1);
        } else {
            tc_engine_set_paused(&player.engine, 0);
        }
        if (!strncmp(line, "SEEK\t", 5) && player.engine.cur_open) {
            uint64_t frame = player.state.pos_ms * player.engine.cur.sample_rate / 1000u;
            if (tc_engine_seek_frame(&player.engine, frame) == TC_OK)
                player.position_frames = player.state.pos_ms * player.engine.out_rate / 1000u;
        }
        if (before.play_state == TC_PLAY_PLAYING &&
            (!strcmp(line, "NEXT") || !strcmp(line, "PREV") ||
             !strcmp(line, "STOP") || !strncmp(line, "PLAY\t", 5)) &&
            strncmp(result.reply, "ERR", 3) != 0) {
            tc_player_state after = player.state;
            player.state = before;
            tc_playback_record_end(&player, !strcmp(line, "STOP") ? TC_END_QUIT : TC_END_SKIP);
            player.state = after;
        }
        if (!strncmp(line, "MOOD\t", 5) || !strncmp(line, "LIFT\t", 5) ||
            !strncmp(line, "FOCUS\t", 6) || !strncmp(line, "SHUFFLE\t", 8) ||
            !strncmp(line, "REPEAT\t", 7) || !strncmp(line, "QUEUE\t", 6) ||
            !strncmp(line, "RATE\t", 5) || !strncmp(line, "BLOCK\t", 6) ||
            !strncmp(line, "UNBLOCK\t", 8)) tc_engine_cancel_next(&player.engine);
        if (!strncmp(line, "RATE\t", 5) || !strncmp(line, "BLOCK\t", 6) ||
            !strncmp(line, "UNBLOCK\t", 8)) tc_playback_refresh_preferences(&player);
        tc_engine_set_volume(&player.engine, (float)player.state.volume / 100.0f);
        if (result.state_dirty) (void)tc_state_save_atomic(&player.state, player.state_path);
    }
    (*env)->ReleaseStringUTFChars(env, command, line);
    return (*env)->NewStringUTF(env, result.reply);
}

JNIEXPORT jstring JNICALL
Java_org_thoughtcrime_player_NativeCore_status(JNIEnv *env, jclass cls) {
    tc_proto_result result;
    (void)cls;
    if (!player.initialized) return (*env)->NewStringUTF(env, "ERR");
    tc_proto_handle(&player.state, "STATUS", NULL, NULL, &result);
    return (*env)->NewStringUTF(env, result.reply);
}

JNIEXPORT jint JNICALL
Java_org_thoughtcrime_player_NativeCore_render(JNIEnv *env, jclass cls, jfloatArray output) {
    jsize samples;
    jfloat *buf;
    size_t frames, available;
    (void)cls;
    if (!player.initialized || player.state.play_state != TC_PLAY_PLAYING || output == NULL)
        return 0;
    samples = (*env)->GetArrayLength(env, output);
    if (samples <= 0 || (samples & 1)) return 0;
    frames = (size_t)samples / 2u;
    (void)tc_engine_pump(&player.engine, frames);
    available = tc_ring_avail_read(&player.engine.ring);
    if (available == 0) {
        tc_playback_record_end(&player, TC_END_FINISH);
        player.state.play_state = TC_PLAY_STOPPED;
        player.state.pos_ms = 0;
        (void)tc_state_save_atomic(&player.state, player.state_path);
        return 0;
    }
    if (frames > available) frames = available;
    buf = (*env)->GetFloatArrayElements(env, output, NULL);
    if (buf == NULL) return 0;
    tc_engine_render_callback(&player.engine, buf, frames);
    (*env)->ReleaseFloatArrayElements(env, output, buf, 0);
    player.position_frames += frames;
    player.state.pos_ms = player.position_frames * 1000u / player.engine.out_rate;
    if (player.transitions != player.engine.transition_count) {
        player.transitions = player.engine.transition_count;
        tc_playback_record_end(&player, TC_END_FINISH);
        if (player.prepared_source == TC_SRC_QUEUE && player.state.queue_count) {
            memmove(player.state.queue, player.state.queue + 1,
                    (player.state.queue_count - 1u) * sizeof(player.state.queue[0]));
            player.state.queue_count--;
        }
        player.state.current_idx = player.prepared_idx;
        player.source = player.prepared_source;
        player.position_frames = 0;
        player.state.pos_ms = 0;
    }
    return (jint)frames;
}

JNIEXPORT jint JNICALL
Java_org_thoughtcrime_player_NativeCore_rate(JNIEnv *env, jclass cls) {
    (void)env; (void)cls;
    return player.initialized ? (jint)player.engine.out_rate : 0;
}

JNIEXPORT jint JNICALL
Java_org_thoughtcrime_player_NativeCore_trackIndex(JNIEnv *env, jclass cls) {
    (void)env; (void)cls;
    if (!player.initialized || !player.has_library ||
        player.state.current_idx >= player.library.track_count ||
        player.state.current_idx > 0x7fffffffU) return -1;
    return (jint)player.state.current_idx;
}

JNIEXPORT jbyteArray JNICALL
Java_org_thoughtcrime_player_NativeCore_title(JNIEnv *env, jclass cls) {
    tc_track_rec track;
    const char *title;
    size_t len;
    jbyteArray result;
    (void)cls;
    if (!player.initialized || !player.has_library ||
        tc_library_get_track(&player.library, player.state.current_idx, &track) != TC_OK)
        return (*env)->NewByteArray(env, 0);
    title = tc_library_str(&player.library, track.title_str);
    len = strlen(title);
    if (len > 4096u) len = 4096u;
    result = (*env)->NewByteArray(env, (jsize)len);
    if (result != NULL) (*env)->SetByteArrayRegion(env, result, 0, (jsize)len, (const jbyte *)title);
    return result;
}

JNIEXPORT jstring JNICALL
Java_org_thoughtcrime_player_NativeCore_scan(JNIEnv *env, jclass cls, jstring music, jstring state) {
    const char *m, *s;
    tc_scan_stats stats;
    tc_status result;
    char msg[160];
    (void)cls;
    if (music == NULL || state == NULL) return (*env)->NewStringUTF(env, "Invalid path");
    m = (*env)->GetStringUTFChars(env, music, NULL);
    if (m == NULL) return NULL;
    s = (*env)->GetStringUTFChars(env, state, NULL);
    if (s == NULL) { (*env)->ReleaseStringUTFChars(env, music, m); return NULL; }
    result = tc_scan_directory(m, s, &stats);
    (*env)->ReleaseStringUTFChars(env, state, s);
    (*env)->ReleaseStringUTFChars(env, music, m);
    if (result == TC_OK)
        snprintf(msg, sizeof(msg), "%u tracks indexed", stats.total_tracks);
    else snprintf(msg, sizeof(msg), "Scan failed: %s", tc_status_str(result));
    return (*env)->NewStringUTF(env, msg);
}

/* Called by the SDL window. Post to the service worker through Java. */
void tc_android_ui_command(const char *command) {
    JNIEnv *env = NULL;
    int attached = 0;
    jstring text;
    if (vm == NULL || command == NULL) return;
    if ((*vm)->GetEnv(vm, (void **)&env, JNI_VERSION_1_6) != JNI_OK) {
        if ((*vm)->AttachCurrentThread(vm, &env, NULL) != JNI_OK) return;
        attached = 1;
    }
    pthread_mutex_lock(&bridge_lock);
    if (service_class != NULL && post_method != NULL) {
        text = (*env)->NewStringUTF(env, command);
        if (text != NULL) {
            (*env)->CallStaticVoidMethod(env, service_class, post_method, text);
            (*env)->DeleteLocalRef(env, text);
        }
    }
    pthread_mutex_unlock(&bridge_lock);
    if (attached) (*vm)->DetachCurrentThread(vm);
}
