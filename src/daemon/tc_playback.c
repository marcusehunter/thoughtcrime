/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "daemon/tc_playback.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void tc_playback_free_smart(tc_playback *p) {
    if (p->has_smart) tc_smart_free(&p->smart);
    free(p->meta);
    p->meta = NULL;
    p->has_smart = 0;
}

void tc_playback_refresh_preferences(tc_playback *p) {
    uint32_t i, j;
    if (!p->meta) return;
    for (i = 0; i < p->library.track_count; i++) {
        tc_track_rec tr;
        tc_track_meta_lite *m = &p->meta[i];
        if (tc_library_get_track(&p->library, i, &tr) != TC_OK) continue;
        m->blocked = m->rated = 0;
        for (j = 0; j < p->state.rating_count; j++) {
            if (p->state.ratings[j].track_id == tr.track_id) {
                m->rated = 1; m->stars = p->state.ratings[j].stars;
            }
        }
        for (j = 0; j < p->state.block_count; j++) {
            const tc_block_entry *b = &p->state.blocks[j];
            if ((b->scope == 0 && b->id == tr.track_id) ||
                (b->scope == 1 && b->id == tr.artist_id) ||
                (b->scope == 2 && b->id == tr.genre_id)) m->blocked = 1;
        }
    }
}

static void tc_playback_init_smart(tc_playback *p) {
    uint32_t i;
    int64_t now = 0;
    if (!p->library.track_count) return;
    p->meta = (tc_track_meta_lite *)calloc(p->library.track_count, sizeof(*p->meta));
    if (p->meta == NULL) return;
    (void)tc_wall_time_sec(&now);
    if (tc_smart_init(&p->smart, (uint64_t)now, p->library.genre_count,
                      p->library.artist_count, p->library.album_count,
                      p->library.track_count) != TC_OK) {
        free(p->meta); p->meta = NULL; return;
    }
    p->has_smart = 1;
    for (i = 0; i < p->library.artist_count; i++) {
        tc_artist_rec artist;
        if (tc_library_get_artist(&p->library, i, &artist) == TC_OK)
            tc_smart_set_artist_tracks(&p->smart, i, artist.track_count);
    }
    for (i = 0; i < p->library.track_count; i++) {
        tc_track_rec tr;
        if (tc_library_get_track(&p->library, i, &tr) != TC_OK) {
            p->meta[i].blocked = 1;
            continue;
        }
        p->meta[i].genre_id = tr.genre_id;
        p->meta[i].artist_id = tr.artist_id;
        p->meta[i].album_id = tr.album_id;
        p->meta[i].mood_e = tr.mood_energy;
        p->meta[i].mood_b = tr.mood_brightness;
    }
    tc_playback_refresh_preferences(p);
    (void)tc_event_log_rebuild(&p->smart, p->event_path, p->meta, p->library.track_count);
}

void tc_playback_record_end(tc_playback *p, tc_end_reason reason) {
    tc_event ev;
    tc_track_rec tr;
    int64_t now = 0;
    if (!p->has_smart || p->state.private_mode ||
        (p->source == TC_SRC_ORDER && p->state.repeat == TC_REPEAT_ONE) ||
        tc_library_get_track(&p->library, p->state.current_idx, &tr) != TC_OK) return;
    (void)tc_wall_time_sec(&now);
    memset(&ev, 0, sizeof(ev));
    ev.time_sec = now;
    ev.track_idx = p->state.current_idx;
    ev.source = p->source;
    ev.heard_ms = p->state.pos_ms > UINT32_MAX ? UINT32_MAX : (uint32_t)p->state.pos_ms;
    ev.total_ms = tr.duration_ms;
    ev.end_reason = reason;
    ev.mood_set = p->state.mood_set;
    ev.mood_e = p->state.mood_energy;
    ev.mood_b = p->state.mood_brightness;
    ev.vibe_e = p->smart.vibe_e;
    ev.vibe_b = p->smart.vibe_b;
    tc_smart_record(&p->smart, &ev, &p->meta[ev.track_idx], 0);
    (void)tc_event_log_append(p->event_path, &ev);
}

int tc_playback_load_library(tc_playback *p) {
    tc_playback_free_smart(p);
    if (p->has_library) tc_library_close(&p->library);
    p->has_library = 0;
    if (tc_library_open_current(p->dir, &p->library) != TC_OK) return 0;
    p->has_library = 1;
    tc_playback_init_smart(p);
    return 1;
}

static int tc_playback_track_spec(tc_playback *p, uint32_t index, tc_track_spec *spec) {
    tc_track_rec track;
    tc_album_rec album;
    const char *path;
    if (!p->has_library || tc_library_get_track(&p->library, index, &track) != TC_OK)
        return 0;
    path = tc_library_str(&p->library, track.path_str);
    if (path[0] == 0 || strlen(path) >= sizeof(spec->path)) return 0;
    memset(spec, 0, sizeof(*spec));
    memcpy(spec->path, path, strlen(path) + 1);
    spec->rg_track_gain_db = track.rg_track_gain_db;
    spec->rg_track_peak = track.rg_track_peak;
    if (tc_library_get_album(&p->library, track.album_id, &album) == TC_OK) {
        spec->rg_album_gain_db = album.rg_album_gain_db;
        spec->rg_album_peak = album.rg_album_peak;
    }
    return 1;
}

int tc_playback_next_track(void *userdata, tc_track_spec *spec) {
    tc_playback *p = (tc_playback *)userdata;
    uint32_t index;
    int64_t now = 0;
    if (!p->has_library || p->library.track_count == 0) return 0;
    if (tc_wall_time_sec(&now) == TC_OK && tc_state_prune_blocks(&p->state, now))
        tc_playback_refresh_preferences(p);
    p->prepared_source = TC_SRC_ORDER;
    if (p->state.queue_count) {
        index = p->state.queue[0];
        p->prepared_source = TC_SRC_QUEUE;
    } else if (p->state.repeat == TC_REPEAT_ONE) {
        index = p->state.current_idx;
    } else if (p->state.shuffle == TC_SHUFFLE_SMART && p->has_smart) {
        int control = 0;
        int64_t now = 0;
        uint32_t i;
        int eligible = 0;
        for (i = 0; i < p->library.track_count; i++) if (!p->meta[i].blocked) eligible = 1;
        if (!eligible) return 0;
        (void)tc_wall_time_sec(&now);
        index = tc_smart_pick(&p->smart, p->meta, p->library.track_count, now,
            p->state.mood_set, p->state.mood_energy, p->state.mood_brightness,
            p->state.lift_mode, p->state.focus, &control);
        p->prepared_source = control ? TC_SRC_CONTROL : TC_SRC_SMART;
    } else if (p->state.shuffle == TC_SHUFFLE_PLAIN) {
        uint32_t i, count = 0, choice;
        uint64_t x = p->random_state;
        for (i = 0; i < p->library.track_count; i++)
            if ((!p->meta || !p->meta[i].blocked) &&
                (i != p->state.current_idx || p->library.track_count == 1)) count++;
        if (!count) return 0;
        x ^= x << 13; x ^= x >> 7; x ^= x << 17;
        p->random_state = x;
        choice = (uint32_t)(x % count);
        index = 0;
        for (i = 0; i < p->library.track_count; i++) {
            if ((p->meta && p->meta[i].blocked) ||
                (i == p->state.current_idx && p->library.track_count != 1)) continue;
            if (choice-- == 0) { index = i; break; }
        }
    } else {
        index = p->state.current_idx + 1u;
        while (index < p->library.track_count && p->meta && p->meta[index].blocked) index++;
    }
    if (index >= p->library.track_count) {
        if (p->state.repeat != TC_REPEAT_ALL) return 0;
        index = 0;
        while (index < p->library.track_count && p->meta && p->meta[index].blocked) index++;
        if (index >= p->library.track_count) return 0;
    }
    if (!tc_playback_track_spec(p, index, spec)) return 0;
    p->prepared_idx = index;
    return 1;
}

int tc_playback_open_track(tc_playback *p) {
    tc_track_spec spec;
    if (!tc_playback_track_spec(p, p->state.current_idx, &spec)) return 0;
    if (tc_engine_play_track(&p->engine, &spec) != TC_OK) return 0;
    p->transitions = p->engine.transition_count;
    p->opened_idx = p->state.current_idx;
    p->position_frames = 0;
    p->source = TC_SRC_MANUAL;
    tc_engine_set_volume(&p->engine, (float)p->state.volume / 100.0f);
    tc_engine_set_paused(&p->engine, 0);
    return 1;
}

tc_status tc_playback_init(tc_playback *p, const tc_config *cfg,
                           const char *dir, const char *state_path, int headless) {
    int64_t now = 0;
    if (!p || !cfg || !dir || !state_path) return TC_ERR_INVALID;
    memset(p, 0, sizeof(*p));
    if (strlen(dir) >= sizeof(p->dir) || strlen(state_path) >= sizeof(p->state_path) ||
        snprintf(p->event_path, sizeof(p->event_path), "%s/events.log", dir) >=
            (int)sizeof(p->event_path)) return TC_ERR_OVERFLOW;
    strcpy(p->dir, dir);
    strcpy(p->state_path, state_path);
    p->config = *cfg;
    p->headless = headless;
    if (tc_engine_init(&p->engine, cfg->output_rate, 2, cfg->ring_ms) != TC_OK)
        return TC_ERR_NO_MEMORY;
    p->initialized = 1;
    (void)tc_wall_time_sec(&now);
    p->random_state = (uint64_t)now | 1u;
    tc_engine_set_rg(&p->engine, (tc_rg_mode)cfg->rg_mode, cfg->preamp_db, cfg->clip_prevent);
    tc_engine_set_paused(&p->engine, 1);
    tc_engine_set_next_callback(&p->engine, tc_playback_next_track, p);
    (void)tc_playback_load_library(p);
    return TC_OK;
}

void tc_playback_close(tc_playback *p) {
    if (!p || !p->initialized) return;
    tc_audio_device_stop(p->device);
    p->device = NULL;
    tc_engine_free(&p->engine);
    tc_playback_free_smart(p);
    if (p->has_library) tc_library_close(&p->library);
    p->initialized = 0;
}

static tc_status start_device(tc_playback *p) {
    if (p->device) return TC_OK;
    (void)tc_engine_pump(&p->engine, tc_ring_avail_write(&p->engine.ring));
    return p->headless ? tc_audio_device_start_null(&p->engine, &p->device) :
                         tc_audio_device_start(&p->engine, &p->device);
}

void tc_playback_apply(tc_playback *p, const tc_player_state *before,
                       const char *line, tc_proto_result *result) {
    int change, seek, stop;
    tc_ev_source old_source;
    if (!p || !p->initialized || !before || !line || !result ||
        strncmp(result->reply, "OK", 2) != 0) return;
    change = before->current_idx != p->state.current_idx ||
             strncmp(line, "PLAY\t", 5) == 0 ||
             strcmp(line, "NEXT") == 0 || strcmp(line, "PREV") == 0;
    seek = strncmp(line, "SEEK\t", 5) == 0;
    stop = p->state.play_state == TC_PLAY_STOPPED;
    old_source = p->source;
    /* Stop the callback before resetting the ring. */
    if ((change || seek || stop) && p->device) {
        tc_audio_device_stop(p->device);
        p->device = NULL;
    }
    if (p->state.play_state == TC_PLAY_PLAYING) {
        if (before->play_state == TC_PLAY_STOPPED || change || !p->engine.cur_open ||
            p->opened_idx != p->state.current_idx) {
            if (!tc_playback_open_track(p)) {
                p->state = *before;
                snprintf(result->reply, sizeof(result->reply), "ERR\tNOT_FOUND\tNo playable track\n");
                result->event[0] = 0;
                result->state_dirty = 0;
                if (before->play_state == TC_PLAY_PLAYING) {
                    tc_engine_set_paused(&p->engine, 0);
                    (void)start_device(p);
                }
                return;
            }
            p->position_frames = atomic_load_explicit(&p->engine.rendered_frames, memory_order_relaxed);
        }
        tc_engine_set_paused(&p->engine, 0);
        if (!seek && start_device(p) != TC_OK) {
            tc_engine_set_paused(&p->engine, 1);
            p->state.play_state = TC_PLAY_PAUSED;
            snprintf(result->reply, sizeof(result->reply), "ERR\tAUDIO\tCannot open audio output\n");
            result->event[0] = 0;
            result->state_dirty = 1;
        }
    } else {
        tc_engine_set_paused(&p->engine, 1);
    }
    if (seek && p->engine.cur_open) {
        uint64_t ms = p->state.pos_ms;
        uint64_t rate = p->engine.cur.sample_rate;
        if (rate && ms <= UINT64_MAX / rate &&
            tc_engine_seek_frame(&p->engine, ms * rate / 1000u) == TC_OK) {
            p->position_frames = atomic_load_explicit(&p->engine.rendered_frames, memory_order_relaxed);
        } else {
            p->state.pos_ms = before->pos_ms;
            snprintf(result->reply, sizeof(result->reply), "ERR\tBAD_ARG\tCannot seek\n");
            result->state_dirty = 0;
        }
        if (p->state.play_state == TC_PLAY_PLAYING && start_device(p) != TC_OK)
            p->state.play_state = TC_PLAY_PAUSED;
    }
    if (before->play_state == TC_PLAY_PLAYING &&
        (change || stop) && strncmp(result->reply, "OK", 2) == 0) {
        tc_player_state after = p->state;
        tc_ev_source source = p->source;
        p->state = *before;
        p->source = old_source;
        tc_playback_record_end(p, stop ? TC_END_QUIT : TC_END_SKIP);
        p->state = after;
        p->source = source;
    }
    if (!strncmp(line, "MOOD\t", 5) || !strncmp(line, "LIFT\t", 5) ||
        !strncmp(line, "FOCUS\t", 6) || !strncmp(line, "SHUFFLE\t", 8) ||
        !strncmp(line, "REPEAT\t", 7) || !strncmp(line, "QUEUE\t", 6) ||
        !strncmp(line, "RATE\t", 5) || !strncmp(line, "BLOCK\t", 6) ||
        !strncmp(line, "UNBLOCK\t", 8)) tc_engine_cancel_next(&p->engine);
    if (!strncmp(line, "RATE\t", 5) || !strncmp(line, "BLOCK\t", 6) ||
        !strncmp(line, "UNBLOCK\t", 8)) tc_playback_refresh_preferences(p);
    tc_engine_set_volume(&p->engine, (float)p->state.volume / 100.0f);
}

int tc_playback_tick(tc_playback *p) {
    uint64_t rendered;
    size_t pushed;
    if (!p || !p->initialized || p->state.play_state != TC_PLAY_PLAYING) return 0;
    pushed = tc_engine_pump(&p->engine, tc_ring_avail_write(&p->engine.ring));
    rendered = atomic_load_explicit(&p->engine.rendered_frames, memory_order_relaxed);
    if (p->transitions != p->engine.transition_count) {
        tc_playback_record_end(p, TC_END_FINISH);
        p->transitions = p->engine.transition_count;
        if (p->prepared_source == TC_SRC_QUEUE && p->state.queue_count) {
            memmove(p->state.queue, p->state.queue + 1,
                    (p->state.queue_count - 1u) * sizeof(p->state.queue[0]));
            p->state.queue_count--;
        }
        p->state.current_idx = p->prepared_idx;
        p->opened_idx = p->prepared_idx;
        p->source = p->prepared_source;
        p->position_frames = rendered;
        p->state.pos_ms = 0;
        return 1;
    }
    if (rendered >= p->position_frames)
        p->state.pos_ms = (rendered - p->position_frames) * 1000u / p->engine.out_rate;
    if (!pushed && tc_ring_avail_read(&p->engine.ring) == 0) {
        tc_playback_record_end(p, TC_END_FINISH);
        p->state.play_state = TC_PLAY_STOPPED;
        p->state.pos_ms = 0;
        tc_engine_set_paused(&p->engine, 1);
        tc_audio_device_stop(p->device);
        p->device = NULL;
        return 1;
    }
    return 0;
}

