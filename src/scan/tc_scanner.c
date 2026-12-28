/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "platform/tc_platform.h"
#include "scan/tc_scanner.h"

#include "common/tc_library.h"
#include "common/tc_text.h"
#include "scan/tc_audio_scan.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct tc_pending_track {
    tc_meta meta;
    char path[1024];
    uint64_t file_size;
    int64_t file_mtime_sec;
} tc_pending_track;

typedef struct tc_scan_ctx {
    const tc_library *prev;
    int has_prev;
    tc_pending_track *tracks;
    uint32_t count;
    uint32_t cap;
    tc_scan_stats stats;
    tc_scan_progress_fn progress;
    void *progress_userdata;
} tc_scan_ctx;

static int read_current_gen(const char *state_dir, char *out_file,
                            size_t out_cap, uint32_t *out_gen) {
    char cur_path[4096];
    char line[256];
    FILE *fp;
    unsigned int gen = 0;
    size_t len;

    *out_gen = 0;
    out_file[0] = '\0';
    if (snprintf(cur_path, sizeof(cur_path), "%s/current", state_dir) >=
        (int)sizeof(cur_path)) {
        return 0;
    }
    fp = tc_file_open(cur_path, "r");
    if (fp == NULL) return 0;
    if (fgets(line, sizeof(line), fp) == NULL) {
        fclose(fp);
        return 0;
    }
    fclose(fp);
    len = strlen(line);
    while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
        line[--len] = '\0';
    }
    if (sscanf(line, "library-%u.tclib", &gen) == 1) {
        *out_gen = (uint32_t)gen;
    }
    if (len >= out_cap) return 0;
    memcpy(out_file, line, len + 1);
    return len > 0;
}

static int find_prev_unchanged(const tc_library *prev, const char *path,
                               uint64_t size, int64_t mtime_sec,
                               tc_meta *out_meta) {
    uint32_t i;
    for (i = 0; i < prev->track_count; i++) {
        tc_track_rec tr;
        if (tc_library_get_track(prev, i, &tr) != TC_OK) continue;
        if (tr.file_size == size && tr.file_mtime_sec == mtime_sec &&
            strcmp(tc_library_str(prev, tr.path_str), path) == 0) {
            tc_genre_rec g;
            tc_artist_rec ar;
            tc_album_rec al;
            tc_meta_init(out_meta);
            out_meta->track_id = tr.track_id;
            out_meta->format = tr.format;
            out_meta->disc_num = tr.disc_num;
            out_meta->track_num = tr.track_num;
            out_meta->year = tr.year;
            out_meta->duration_ms = tr.duration_ms;
            out_meta->sample_rate = tr.sample_rate;
            out_meta->channels = tr.channels;
            out_meta->rg_track_gain_db = tr.rg_track_gain_db;
            out_meta->rg_track_peak = tr.rg_track_peak;
            out_meta->has_rg_track = (tr.flags & TC_TRACK_FLAG_HAS_RG) != 0;
            out_meta->rg_from_tag = (tr.flags & TC_TRACK_FLAG_RG_FROM_TAG) != 0;
            out_meta->mood_energy = tr.mood_energy;
            out_meta->mood_brightness = tr.mood_brightness;
            snprintf(out_meta->title, sizeof(out_meta->title), "%s",
                     tc_library_str(prev, tr.title_str));
            snprintf(out_meta->artist, sizeof(out_meta->artist), "%s",
                     tc_library_str(prev, tr.artist_str));
            if (tc_library_get_genre(prev, tr.genre_id, &g) == TC_OK) {
                snprintf(out_meta->genre, sizeof(out_meta->genre), "%s",
                         tc_library_str(prev, g.name_str));
            }
            if (tc_library_get_artist(prev, tr.artist_id, &ar) == TC_OK) {
                snprintf(out_meta->album_artist, sizeof(out_meta->album_artist),
                         "%s", tc_library_str(prev, ar.name_str));
            }
            if (tc_library_get_album(prev, tr.album_id, &al) == TC_OK) {
                snprintf(out_meta->album, sizeof(out_meta->album), "%s",
                         tc_library_str(prev, al.title_str));
                out_meta->rg_album_gain_db = al.rg_album_gain_db;
                out_meta->rg_album_peak = al.rg_album_peak;
            }
            tc_meta_apply_defaults(out_meta);
            return 1;
        }
    }
    return 0;
}

static void on_walk_file(const char *path, uint64_t size, int64_t mtime_sec,
                         void *userdata) {
    tc_scan_ctx *ctx = (tc_scan_ctx *)userdata;
    tc_meta meta;
    tc_pending_track *pt;

    if (tc_detect_format_ext(path) == TC_FMT_UNKNOWN) {
        return;
    }
    if (strlen(path) >= sizeof(pt->path)) {
        ctx->stats.skipped_errors++;
        if (ctx->progress != NULL) ctx->progress(&ctx->stats, ctx->progress_userdata);
        return;
    }

    if (ctx->has_prev &&
        find_prev_unchanged(ctx->prev, path, size, mtime_sec, &meta)) {
        ctx->stats.reused++;
    } else if (tc_scan_file(path, &meta) == TC_OK) {
        ctx->stats.scanned++;
    } else {
        ctx->stats.skipped_errors++;
        if (ctx->progress != NULL) ctx->progress(&ctx->stats, ctx->progress_userdata);
        return;
    }

    if (ctx->count == ctx->cap) {
        uint32_t new_cap = (ctx->cap == 0) ? 16u : ctx->cap * 2u;
        tc_pending_track *next = (tc_pending_track *)realloc(
            ctx->tracks, (size_t)new_cap * sizeof(tc_pending_track));
        if (next == NULL) {
            ctx->stats.skipped_errors++;
            return;
        }
        ctx->tracks = next;
        ctx->cap = new_cap;
    }
    pt = &ctx->tracks[ctx->count++];
    pt->meta = meta;
    snprintf(pt->path, sizeof(pt->path), "%s", path);
    pt->file_size = size;
    pt->file_mtime_sec = mtime_sec;
    if (ctx->progress != NULL) ctx->progress(&ctx->stats, ctx->progress_userdata);
}

static uint32_t find_or_add_genre(tc_library_builder *b, const char *name) {
    char folded[TC_META_STR_CAP];
    uint32_t name_off = 0, search_off = 0, i, id = 0;
    tc_genre_rec rec;

    (void)tc_lib_builder_intern(b, name, &name_off);
    for (i = 0; i < b->genre_count; i++) {
        if (b->genres[i].name_str == name_off) {
            b->genres[i].track_count++;
            return i;
        }
    }
    tc_search_fold(name, folded, sizeof(folded));
    (void)tc_lib_builder_intern(b, folded, &search_off);
    memset(&rec, 0, sizeof(rec));
    rec.name_str = name_off;
    rec.search_str = search_off;
    rec.track_count = 1u;
    (void)tc_lib_builder_add_genre(b, &rec, &id);
    return id;
}

static uint32_t find_or_add_artist(tc_library_builder *b, const char *name,
                                   uint32_t genre_id) {
    char folded[TC_META_STR_CAP];
    uint32_t name_off = 0, search_off = 0, i, id = 0;
    tc_artist_rec rec;

    (void)tc_lib_builder_intern(b, name, &name_off);
    for (i = 0; i < b->artist_count; i++) {
        if (b->artists[i].name_str == name_off) {
            b->artists[i].track_count++;
            return i;
        }
    }
    tc_search_fold(name, folded, sizeof(folded));
    (void)tc_lib_builder_intern(b, folded, &search_off);
    memset(&rec, 0, sizeof(rec));
    rec.name_str = name_off;
    rec.search_str = search_off;
    rec.genre_id = genre_id;
    rec.track_count = 1u;
    rec.album_count = 0u;
    (void)tc_lib_builder_add_artist(b, &rec, &id);
    return id;
}

static uint32_t find_or_add_album(tc_library_builder *b, const char *title,
                                  uint32_t artist_id, uint32_t genre_id,
                                  uint16_t year, float rg_gain, float rg_peak) {
    char folded[TC_META_STR_CAP];
    uint32_t title_off = 0, search_off = 0, i, id = 0;
    tc_album_rec rec;

    (void)tc_lib_builder_intern(b, title, &title_off);
    for (i = 0; i < b->album_count; i++) {
        if (b->albums[i].title_str == title_off &&
            b->albums[i].artist_id == artist_id) {
            b->albums[i].track_count++;
            return i;
        }
    }
    tc_search_fold(title, folded, sizeof(folded));
    (void)tc_lib_builder_intern(b, folded, &search_off);
    memset(&rec, 0, sizeof(rec));
    rec.title_str = title_off;
    rec.search_str = search_off;
    rec.artist_id = artist_id;
    rec.genre_id = genre_id;
    rec.year = year;
    rec.track_count = 1u;
    rec.rg_album_gain_db = rg_gain;
    rec.rg_album_peak = rg_peak;
    (void)tc_lib_builder_add_album(b, &rec, &id);
    if (artist_id < b->artist_count) {
        b->artists[artist_id].album_count++;
    }
    return id;
}

tc_status tc_scan_directory_progress(const char *music_dir, const char *state_dir,
                                     tc_scan_stats *out_stats,
                                     tc_scan_progress_fn progress, void *userdata) {
    tc_library prev;
    tc_library_builder b;
    tc_scan_ctx ctx;
    char cur_file[256];
    char prev_path[4096];
    char lib_name[64];
    char tmp_path[4096];
    char dst_path[4096];
    char cur_tmp[4096];
    char cur_dst[4096];
    uint32_t prev_gen = 0, next_gen, i;
    tc_status st;
    FILE *fp;

    if (music_dir == NULL || state_dir == NULL) {
        return TC_ERR_INVALID;
    }
    st = tc_dir_ensure(state_dir);
    if (st != TC_OK) return st;

    memset(&ctx, 0, sizeof(ctx));
    ctx.progress = progress;
    ctx.progress_userdata = userdata;
    memset(&prev, 0, sizeof(prev));
    if (read_current_gen(state_dir, cur_file, sizeof(cur_file), &prev_gen)) {
        if (snprintf(prev_path, sizeof(prev_path), "%s/%s", state_dir,
                     cur_file) < (int)sizeof(prev_path)) {
            if (tc_library_open_file(prev_path, &prev) == TC_OK) {
                ctx.prev = &prev;
                ctx.has_prev = 1;
            }
        }
    }

    st = tc_dir_walk(music_dir, on_walk_file, &ctx);
    if (ctx.has_prev) tc_library_close(&prev);
    if (st != TC_OK) {
        free(ctx.tracks);
        return st;
    }

    st = tc_lib_builder_init(&b);
    if (st != TC_OK) {
        free(ctx.tracks);
        return st;
    }

    for (i = 0; i < ctx.count; i++) {
        const tc_pending_track *pt = &ctx.tracks[i];
        const tc_meta *m = &pt->meta;
        char raw_search[1024];
        char folded_search[1024];
        tc_track_rec tr;
        uint32_t gid, aid, alid;

        gid = find_or_add_genre(&b, m->genre);
        aid = find_or_add_artist(&b, m->album_artist, gid);
        alid = find_or_add_album(&b, m->album, aid, gid, m->year,
                                 m->rg_album_gain_db, m->rg_album_peak);

        snprintf(raw_search, sizeof(raw_search), "%s %s %s %s",
                 m->title, m->artist, m->album, m->genre);
        tc_search_fold(raw_search, folded_search, sizeof(folded_search));

        memset(&tr, 0, sizeof(tr));
        tr.track_id = m->track_id;
        (void)tc_lib_builder_intern(&b, m->title, &tr.title_str);
        (void)tc_lib_builder_intern(&b, m->artist, &tr.artist_str);
        (void)tc_lib_builder_intern(&b, pt->path, &tr.path_str);
        (void)tc_lib_builder_intern(&b, folded_search, &tr.search_str);
        tr.genre_id = gid;
        tr.artist_id = aid;
        tr.album_id = alid;
        tr.disc_num = m->disc_num;
        tr.track_num = m->track_num;
        tr.year = m->year;
        tr.format = m->format;
        tr.flags = (uint8_t)((m->has_rg_track ? TC_TRACK_FLAG_HAS_RG : 0u) |
                             (m->rg_from_tag ? TC_TRACK_FLAG_RG_FROM_TAG : 0u));
        tr.duration_ms = m->duration_ms;
        tr.sample_rate = m->sample_rate;
        tr.channels = m->channels;
        tr.rg_track_gain_db = m->rg_track_gain_db;
        tr.rg_track_peak = m->rg_track_peak;
        tr.mood_energy = m->mood_energy;
        tr.mood_brightness = m->mood_brightness;
        tr.file_size = pt->file_size;
        tr.file_mtime_sec = pt->file_mtime_sec;
        st = tc_lib_builder_add_track(&b, &tr);
        if (st != TC_OK) {
            tc_lib_builder_free(&b);
            free(ctx.tracks);
            return st;
        }
    }

    next_gen = prev_gen + 1u;
    snprintf(lib_name, sizeof(lib_name), "library-%u.tclib", next_gen);
    snprintf(tmp_path, sizeof(tmp_path), "%s/%s.tmp", state_dir, lib_name);
    snprintf(dst_path, sizeof(dst_path), "%s/%s", state_dir, lib_name);
    snprintf(cur_tmp, sizeof(cur_tmp), "%s/current.tmp", state_dir);
    snprintf(cur_dst, sizeof(cur_dst), "%s/current", state_dir);

    st = tc_lib_builder_write_file(&b, tmp_path);
    tc_lib_builder_free(&b);
    if (st != TC_OK) {
        free(ctx.tracks);
        return st;
    }
    st = tc_file_replace_atomic(tmp_path, dst_path);
    if (st != TC_OK) {
        free(ctx.tracks);
        return st;
    }

    fp = tc_file_open(cur_tmp, "w");
    if (fp == NULL) {
        free(ctx.tracks);
        return TC_ERR_IO;
    }
    if (fprintf(fp, "%s\n", lib_name) < 0 || fflush(fp) != 0 || fclose(fp) != 0) {
        free(ctx.tracks);
        return TC_ERR_IO;
    }
    st = tc_file_replace_atomic(cur_tmp, cur_dst);
    ctx.stats.total_tracks = ctx.count;
    ctx.stats.generation = next_gen;
    if (out_stats != NULL) *out_stats = ctx.stats;
    free(ctx.tracks);
    return st;
}

tc_status tc_scan_directory(const char *music_dir, const char *state_dir,
                            tc_scan_stats *out_stats) {
    return tc_scan_directory_progress(music_dir, state_dir, out_stats, NULL, NULL);
}
