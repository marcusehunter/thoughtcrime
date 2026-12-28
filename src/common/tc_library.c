/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "platform/tc_platform.h"
#include "tc_library.h"

#include <stdio.h>
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

static const uint8_t TC_MAGIC[8] = {'T', 'C', 'L', 'I', 'B', 0, 0, 0};

static uint16_t read_u16_le(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t read_u32_le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t read_u64_le(const uint8_t *p) {
    return (uint64_t)read_u32_le(p) |
           ((uint64_t)read_u32_le(p + 4) << 32);
}

static float read_f32_le(const uint8_t *p) {
    uint32_t bits = read_u32_le(p);
    float f;
    memcpy(&f, &bits, sizeof(f));
    return f;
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

static void write_u64_le(uint8_t *p, uint64_t v) {
    write_u32_le(p, (uint32_t)(v & 0xFFFFFFFFu));
    write_u32_le(p + 4, (uint32_t)((v >> 32) & 0xFFFFFFFFu));
}

static void write_f32_le(uint8_t *p, float f) {
    uint32_t bits;
    memcpy(&bits, &f, sizeof(bits));
    write_u32_le(p, bits);
}

static int range_valid(size_t total, uint32_t off, uint32_t count,
                       uint32_t elem_size) {
    uint64_t bytes = (uint64_t)count * (uint64_t)elem_size;
    if ((uint64_t)off > total) {
        return 0;
    }
    if (bytes > (uint64_t)(total - off)) {
        return 0;
    }
    return 1;
}

static int str_off_valid(const tc_library *lib, uint32_t off) {
    if (off >= lib->strings_size) {
        return 0;
    }
    /* Ensure NUL termination exists within string table. */
    return memchr(lib->buf + lib->strings_off + off, '\0',
                  lib->strings_size - off) != NULL;
}

tc_status tc_library_open_buffer(const uint8_t *data, size_t size,
                                 tc_library *out) {
    uint32_t version;
    uint64_t total_size;

    if (data == NULL || out == NULL) {
        return TC_ERR_INVALID;
    }
    memset(out, 0, sizeof(*out));
    if (size < TC_LIB_HEADER_SIZE || size > UINT32_MAX) {
        return TC_ERR_INVALID;
    }
    if (memcmp(data, TC_MAGIC, sizeof(TC_MAGIC)) != 0) {
        return TC_ERR_INVALID;
    }
    version = read_u32_le(data + 8);
    if (version != TC_LIB_VERSION) {
        return TC_ERR_UNSUPPORTED;
    }

    out->genre_count = read_u32_le(data + 16);
    out->artist_count = read_u32_le(data + 20);
    out->album_count = read_u32_le(data + 24);
    out->track_count = read_u32_le(data + 28);
    out->genres_off = read_u32_le(data + 32);
    out->artists_off = read_u32_le(data + 36);
    out->albums_off = read_u32_le(data + 40);
    out->tracks_off = read_u32_le(data + 44);
    out->strings_off = read_u32_le(data + 48);
    out->strings_size = read_u32_le(data + 52);
    total_size = read_u64_le(data + 56);

    if (total_size != (uint64_t)size) {
        return TC_ERR_INVALID;
    }
    if (!range_valid(size, out->genres_off, out->genre_count, TC_LIB_GENRE_SIZE) ||
        !range_valid(size, out->artists_off, out->artist_count, TC_LIB_ARTIST_SIZE) ||
        !range_valid(size, out->albums_off, out->album_count, TC_LIB_ALBUM_SIZE) ||
        !range_valid(size, out->tracks_off, out->track_count, TC_LIB_TRACK_SIZE) ||
        !range_valid(size, out->strings_off, out->strings_size, 1u) ||
        out->strings_size == 0) {
        return TC_ERR_INVALID;
    }
    if (data[out->strings_off + out->strings_size - 1] != '\0') {
        return TC_ERR_INVALID;
    }

    out->buf = data;
    out->size = size;
    return TC_OK;
}

tc_status tc_library_open_current(const char *dir, tc_library *out) {
    char current[1280], name[256], path[1536], *end;
    unsigned long generation;
    size_t len;
    FILE *fp;
    if (!dir || !out) return TC_ERR_INVALID;
    if (snprintf(current, sizeof(current), "%s/current", dir) >= (int)sizeof(current))
        return TC_ERR_OVERFLOW;
    fp = tc_file_open(current, "r");
    if (!fp) return TC_ERR_NOT_FOUND;
    if (!fgets(name, sizeof(name), fp)) { fclose(fp); return TC_ERR_INVALID; }
    fclose(fp);
    len = strlen(name);
    while (len && (name[len - 1] == '\n' || name[len - 1] == '\r')) name[--len] = 0;
    if (strncmp(name, "library-", 8) || name[8] < '0' || name[8] > '9') return TC_ERR_INVALID;
    errno = 0;
    generation = strtoul(name + 8, &end, 10);
    if (errno == ERANGE || generation > UINT_MAX || strcmp(end, ".tclib")) return TC_ERR_INVALID;
    if (snprintf(path, sizeof(path), "%s/library-%u.tclib", dir, (unsigned int)generation) >=
        (int)sizeof(path)) return TC_ERR_OVERFLOW;
    return tc_library_open_file(path, out);
}

tc_status tc_library_open_file(const char *path, tc_library *out) {
    tc_mmap map;
    tc_status st;

    if (path == NULL || out == NULL) {
        return TC_ERR_INVALID;
    }
    memset(out, 0, sizeof(*out));

    st = tc_mmap_open_ro(path, &map);
    if (st == TC_OK) {
        st = tc_library_open_buffer(map.data, map.size, out);
        if (st != TC_OK) {
            tc_mmap_close(&map);
            return st;
        }
        out->map = map;
        out->owns_mmap = 1;
        return TC_OK;
    }

    if (st != TC_ERR_UNSUPPORTED) {
        return st;
    }

    /* Non-mmap fallback (e.g. Cardputer or constrained targets). */
    {
        FILE *fp = tc_file_open(path, "rb");
        long fsize;
        uint8_t *heap;
        if (fp == NULL) {
            return TC_ERR_NOT_FOUND;
        }
        if (fseek(fp, 0, SEEK_END) != 0) {
            fclose(fp);
            return TC_ERR_IO;
        }
        fsize = ftell(fp);
        if (fsize < 0 || fseek(fp, 0, SEEK_SET) != 0) {
            fclose(fp);
            return TC_ERR_IO;
        }
        heap = (uint8_t *)malloc((size_t)fsize);
        if (heap == NULL) {
            fclose(fp);
            return TC_ERR_NO_MEMORY;
        }
        if (fsize > 0 && fread(heap, 1, (size_t)fsize, fp) != (size_t)fsize) {
            free(heap);
            fclose(fp);
            return TC_ERR_IO;
        }
        fclose(fp);
        st = tc_library_open_buffer(heap, (size_t)fsize, out);
        if (st != TC_OK) {
            free(heap);
            return st;
        }
        out->owns_heap = 1;
        return TC_OK;
    }
}

void tc_library_close(tc_library *lib) {
    if (lib == NULL) {
        return;
    }
    if (lib->owns_mmap) {
        tc_mmap_close(&lib->map);
    } else if (lib->owns_heap && lib->buf != NULL) {
        free((void *)lib->buf);
    }
    memset(lib, 0, sizeof(*lib));
}

const char *tc_library_str(const tc_library *lib, uint32_t str_off) {
    if (lib == NULL || lib->buf == NULL || !str_off_valid(lib, str_off)) {
        return "";
    }
    return (const char *)(lib->buf + lib->strings_off + str_off);
}

tc_status tc_library_get_genre(const tc_library *lib, uint32_t idx,
                               tc_genre_rec *out) {
    const uint8_t *p;
    if (lib == NULL || out == NULL || idx >= lib->genre_count) {
        return TC_ERR_INVALID;
    }
    p = lib->buf + lib->genres_off + (size_t)idx * TC_LIB_GENRE_SIZE;
    out->name_str = read_u32_le(p);
    out->search_str = read_u32_le(p + 4);
    out->track_count = read_u32_le(p + 8);
    if (!str_off_valid(lib, out->name_str) ||
        !str_off_valid(lib, out->search_str)) {
        return TC_ERR_INVALID;
    }
    return TC_OK;
}

tc_status tc_library_get_artist(const tc_library *lib, uint32_t idx,
                                tc_artist_rec *out) {
    const uint8_t *p;
    if (lib == NULL || out == NULL || idx >= lib->artist_count) {
        return TC_ERR_INVALID;
    }
    p = lib->buf + lib->artists_off + (size_t)idx * TC_LIB_ARTIST_SIZE;
    out->name_str = read_u32_le(p);
    out->search_str = read_u32_le(p + 4);
    out->genre_id = read_u32_le(p + 8);
    out->track_count = read_u32_le(p + 12);
    out->album_count = read_u32_le(p + 16);
    if (!str_off_valid(lib, out->name_str) ||
        !str_off_valid(lib, out->search_str)) {
        return TC_ERR_INVALID;
    }
    return TC_OK;
}

tc_status tc_library_get_album(const tc_library *lib, uint32_t idx,
                               tc_album_rec *out) {
    const uint8_t *p;
    if (lib == NULL || out == NULL || idx >= lib->album_count) {
        return TC_ERR_INVALID;
    }
    p = lib->buf + lib->albums_off + (size_t)idx * TC_LIB_ALBUM_SIZE;
    out->title_str = read_u32_le(p);
    out->search_str = read_u32_le(p + 4);
    out->artist_id = read_u32_le(p + 8);
    out->genre_id = read_u32_le(p + 12);
    out->year = read_u16_le(p + 16);
    out->track_count = read_u32_le(p + 20);
    out->rg_album_gain_db = read_f32_le(p + 24);
    out->rg_album_peak = read_f32_le(p + 28);
    if (!str_off_valid(lib, out->title_str) ||
        !str_off_valid(lib, out->search_str)) {
        return TC_ERR_INVALID;
    }
    return TC_OK;
}

tc_status tc_library_get_track(const tc_library *lib, uint32_t idx,
                               tc_track_rec *out) {
    const uint8_t *p;
    if (lib == NULL || out == NULL || idx >= lib->track_count) {
        return TC_ERR_INVALID;
    }
    p = lib->buf + lib->tracks_off + (size_t)idx * TC_LIB_TRACK_SIZE;
    out->track_id = read_u64_le(p);
    out->title_str = read_u32_le(p + 8);
    out->artist_str = read_u32_le(p + 12);
    out->path_str = read_u32_le(p + 16);
    out->search_str = read_u32_le(p + 20);
    out->genre_id = read_u32_le(p + 24);
    out->artist_id = read_u32_le(p + 28);
    out->album_id = read_u32_le(p + 32);
    out->disc_num = read_u16_le(p + 36);
    out->track_num = read_u16_le(p + 38);
    out->year = read_u16_le(p + 40);
    out->format = p[42];
    out->flags = p[43];
    out->duration_ms = read_u32_le(p + 44);
    out->sample_rate = read_u32_le(p + 48);
    out->channels = read_u32_le(p + 52);
    out->rg_track_gain_db = read_f32_le(p + 56);
    out->rg_track_peak = read_f32_le(p + 60);
    out->mood_energy = read_f32_le(p + 64);
    out->mood_brightness = read_f32_le(p + 68);
    out->file_size = read_u64_le(p + 72);
    out->file_mtime_sec = (int64_t)read_u64_le(p + 80);
    if (!str_off_valid(lib, out->title_str) ||
        !str_off_valid(lib, out->artist_str) ||
        !str_off_valid(lib, out->path_str) ||
        !str_off_valid(lib, out->search_str)) {
        return TC_ERR_INVALID;
    }
    return TC_OK;
}

/* --- Builder --- */

static tc_status grow_array(void **ptr, uint32_t *cap, uint32_t needed,
                            size_t elem_size) {
    uint32_t new_cap;
    void *next;
    if (needed <= *cap) {
        return TC_OK;
    }
    new_cap = (*cap == 0) ? 16u : *cap * 2u;
    if (new_cap < needed) {
        new_cap = needed;
    }
    next = realloc(*ptr, (size_t)new_cap * elem_size);
    if (next == NULL) {
        return TC_ERR_NO_MEMORY;
    }
    *ptr = next;
    *cap = new_cap;
    return TC_OK;
}

tc_status tc_lib_builder_init(tc_library_builder *b) {
    if (b == NULL) {
        return TC_ERR_INVALID;
    }
    memset(b, 0, sizeof(*b));
    b->strings = (char *)malloc(256);
    if (b->strings == NULL) {
        return TC_ERR_NO_MEMORY;
    }
    b->strings[0] = '\0';
    b->strings_size = 1u;
    b->strings_cap = 256u;
    return TC_OK;
}

void tc_lib_builder_free(tc_library_builder *b) {
    if (b == NULL) {
        return;
    }
    free(b->genres);
    free(b->artists);
    free(b->albums);
    free(b->tracks);
    free(b->strings);
    memset(b, 0, sizeof(*b));
}

tc_status tc_lib_builder_intern(tc_library_builder *b, const char *s,
                                uint32_t *out_off) {
    size_t len;
    uint32_t pos = 0;
    if (b == NULL || out_off == NULL) {
        return TC_ERR_INVALID;
    }
    if (s == NULL || s[0] == '\0') {
        *out_off = 0;
        return TC_OK;
    }
    len = strlen(s);

    /* Linear deduplication keeps small/medium libraries tiny. */
    while (pos < b->strings_size) {
        size_t existing_len = strlen(b->strings + pos);
        if (existing_len == len && memcmp(b->strings + pos, s, len) == 0) {
            *out_off = pos;
            return TC_OK;
        }
        pos += (uint32_t)(existing_len + 1);
    }

    if (len + 1 > (size_t)(UINT32_MAX - b->strings_size)) {
        return TC_ERR_OVERFLOW;
    }
    {
        uint32_t needed = b->strings_size + (uint32_t)(len + 1);
        if (needed > b->strings_cap) {
            uint32_t new_cap = b->strings_cap * 2u;
            char *next;
            while (new_cap < needed) {
                new_cap *= 2u;
            }
            next = (char *)realloc(b->strings, new_cap);
            if (next == NULL) {
                return TC_ERR_NO_MEMORY;
            }
            b->strings = next;
            b->strings_cap = new_cap;
        }
    }
    *out_off = b->strings_size;
    memcpy(b->strings + b->strings_size, s, len + 1);
    b->strings_size += (uint32_t)(len + 1);
    return TC_OK;
}

tc_status tc_lib_builder_add_genre(tc_library_builder *b,
                                   const tc_genre_rec *rec, uint32_t *out_id) {
    tc_status st;
    if (b == NULL || rec == NULL) return TC_ERR_INVALID;
    st = grow_array((void **)&b->genres, &b->genre_cap, b->genre_count + 1,
                    sizeof(tc_genre_rec));
    if (st != TC_OK) return st;
    b->genres[b->genre_count] = *rec;
    if (out_id != NULL) *out_id = b->genre_count;
    b->genre_count++;
    return TC_OK;
}

tc_status tc_lib_builder_add_artist(tc_library_builder *b,
                                    const tc_artist_rec *rec, uint32_t *out_id) {
    tc_status st;
    if (b == NULL || rec == NULL) return TC_ERR_INVALID;
    st = grow_array((void **)&b->artists, &b->artist_cap, b->artist_count + 1,
                    sizeof(tc_artist_rec));
    if (st != TC_OK) return st;
    b->artists[b->artist_count] = *rec;
    if (out_id != NULL) *out_id = b->artist_count;
    b->artist_count++;
    return TC_OK;
}

tc_status tc_lib_builder_add_album(tc_library_builder *b,
                                   const tc_album_rec *rec, uint32_t *out_id) {
    tc_status st;
    if (b == NULL || rec == NULL) return TC_ERR_INVALID;
    st = grow_array((void **)&b->albums, &b->album_cap, b->album_count + 1,
                    sizeof(tc_album_rec));
    if (st != TC_OK) return st;
    b->albums[b->album_count] = *rec;
    if (out_id != NULL) *out_id = b->album_count;
    b->album_count++;
    return TC_OK;
}

tc_status tc_lib_builder_add_track(tc_library_builder *b,
                                   const tc_track_rec *rec) {
    tc_status st;
    if (b == NULL || rec == NULL) return TC_ERR_INVALID;
    st = grow_array((void **)&b->tracks, &b->track_cap, b->track_count + 1,
                    sizeof(tc_track_rec));
    if (st != TC_OK) return st;
    b->tracks[b->track_count++] = *rec;
    return TC_OK;
}

tc_status tc_lib_builder_write_file(const tc_library_builder *b,
                                    const char *path) {
    uint32_t genres_off, artists_off, albums_off, tracks_off, strings_off;
    uint64_t total_size;
    uint8_t hdr[TC_LIB_HEADER_SIZE];
    uint8_t rec[TC_LIB_TRACK_SIZE];
    FILE *fp;
    uint32_t i;

    if (b == NULL || path == NULL || path[0] == '\0') {
        return TC_ERR_INVALID;
    }

    genres_off = TC_LIB_HEADER_SIZE;
    artists_off = genres_off + b->genre_count * TC_LIB_GENRE_SIZE;
    albums_off = artists_off + b->artist_count * TC_LIB_ARTIST_SIZE;
    tracks_off = albums_off + b->album_count * TC_LIB_ALBUM_SIZE;
    strings_off = tracks_off + b->track_count * TC_LIB_TRACK_SIZE;
    total_size = (uint64_t)strings_off + (uint64_t)b->strings_size;

    fp = tc_file_open(path, "wb");
    if (fp == NULL) {
        return TC_ERR_IO;
    }

    memset(hdr, 0, sizeof(hdr));
    memcpy(hdr, TC_MAGIC, sizeof(TC_MAGIC));
    write_u32_le(hdr + 8, TC_LIB_VERSION);
    write_u32_le(hdr + 12, 0u);
    write_u32_le(hdr + 16, b->genre_count);
    write_u32_le(hdr + 20, b->artist_count);
    write_u32_le(hdr + 24, b->album_count);
    write_u32_le(hdr + 28, b->track_count);
    write_u32_le(hdr + 32, genres_off);
    write_u32_le(hdr + 36, artists_off);
    write_u32_le(hdr + 40, albums_off);
    write_u32_le(hdr + 44, tracks_off);
    write_u32_le(hdr + 48, strings_off);
    write_u32_le(hdr + 52, b->strings_size);
    write_u64_le(hdr + 56, total_size);
    if (fwrite(hdr, 1, sizeof(hdr), fp) != sizeof(hdr)) goto io_fail;

    for (i = 0; i < b->genre_count; i++) {
        memset(rec, 0, TC_LIB_GENRE_SIZE);
        write_u32_le(rec + 0, b->genres[i].name_str);
        write_u32_le(rec + 4, b->genres[i].search_str);
        write_u32_le(rec + 8, b->genres[i].track_count);
        if (fwrite(rec, 1, TC_LIB_GENRE_SIZE, fp) != TC_LIB_GENRE_SIZE) goto io_fail;
    }
    for (i = 0; i < b->artist_count; i++) {
        memset(rec, 0, TC_LIB_ARTIST_SIZE);
        write_u32_le(rec + 0, b->artists[i].name_str);
        write_u32_le(rec + 4, b->artists[i].search_str);
        write_u32_le(rec + 8, b->artists[i].genre_id);
        write_u32_le(rec + 12, b->artists[i].track_count);
        write_u32_le(rec + 16, b->artists[i].album_count);
        if (fwrite(rec, 1, TC_LIB_ARTIST_SIZE, fp) != TC_LIB_ARTIST_SIZE) goto io_fail;
    }
    for (i = 0; i < b->album_count; i++) {
        memset(rec, 0, TC_LIB_ALBUM_SIZE);
        write_u32_le(rec + 0, b->albums[i].title_str);
        write_u32_le(rec + 4, b->albums[i].search_str);
        write_u32_le(rec + 8, b->albums[i].artist_id);
        write_u32_le(rec + 12, b->albums[i].genre_id);
        write_u16_le(rec + 16, b->albums[i].year);
        write_u32_le(rec + 20, b->albums[i].track_count);
        write_f32_le(rec + 24, b->albums[i].rg_album_gain_db);
        write_f32_le(rec + 28, b->albums[i].rg_album_peak);
        if (fwrite(rec, 1, TC_LIB_ALBUM_SIZE, fp) != TC_LIB_ALBUM_SIZE) goto io_fail;
    }
    for (i = 0; i < b->track_count; i++) {
        const tc_track_rec *t = &b->tracks[i];
        memset(rec, 0, TC_LIB_TRACK_SIZE);
        write_u64_le(rec + 0, t->track_id);
        write_u32_le(rec + 8, t->title_str);
        write_u32_le(rec + 12, t->artist_str);
        write_u32_le(rec + 16, t->path_str);
        write_u32_le(rec + 20, t->search_str);
        write_u32_le(rec + 24, t->genre_id);
        write_u32_le(rec + 28, t->artist_id);
        write_u32_le(rec + 32, t->album_id);
        write_u16_le(rec + 36, t->disc_num);
        write_u16_le(rec + 38, t->track_num);
        write_u16_le(rec + 40, t->year);
        rec[42] = t->format;
        rec[43] = t->flags;
        write_u32_le(rec + 44, t->duration_ms);
        write_u32_le(rec + 48, t->sample_rate);
        write_u32_le(rec + 52, t->channels);
        write_f32_le(rec + 56, t->rg_track_gain_db);
        write_f32_le(rec + 60, t->rg_track_peak);
        write_f32_le(rec + 64, t->mood_energy);
        write_f32_le(rec + 68, t->mood_brightness);
        write_u64_le(rec + 72, t->file_size);
        write_u64_le(rec + 80, (uint64_t)t->file_mtime_sec);
        if (fwrite(rec, 1, TC_LIB_TRACK_SIZE, fp) != TC_LIB_TRACK_SIZE) goto io_fail;
    }

    if (fwrite(b->strings, 1, b->strings_size, fp) != b->strings_size) {
        goto io_fail;
    }
    if (fflush(fp) != 0 || fclose(fp) != 0) {
        return TC_ERR_IO;
    }
    return TC_OK;

io_fail:
    fclose(fp);
    return TC_ERR_IO;
}
