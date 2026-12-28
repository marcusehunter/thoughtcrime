/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#ifndef TC_LIBRARY_H
#define TC_LIBRARY_H

/*
 * Binary library format (.tclib v1) reader and writer contract.
 * See docs/LIBRARY_FORMAT.md for exact wire layout.
 *
 * Pure ISO C11 (reader works from any caller buffer without mmap, fitting
 * Cardputer). All multi-byte fields are serialized explicitly little-endian.
 */

#include "platform/tc_platform.h"

#include <stddef.h>
#include <stdint.h>

#define TC_LIB_VERSION       1u
#define TC_LIB_HEADER_SIZE   64u
#define TC_LIB_GENRE_SIZE    16u
#define TC_LIB_ARTIST_SIZE   24u
#define TC_LIB_ALBUM_SIZE    32u
#define TC_LIB_TRACK_SIZE    96u

#define TC_FMT_UNKNOWN 0u
#define TC_FMT_FLAC    1u
#define TC_FMT_MP3     2u
#define TC_FMT_VORBIS  3u
#define TC_FMT_OPUS    4u
#define TC_FMT_WAV     5u

#define TC_TRACK_FLAG_HAS_RG     (1u << 0)
#define TC_TRACK_FLAG_RG_FROM_TAG (1u << 1)

typedef struct tc_genre_rec {
    uint32_t name_str;
    uint32_t search_str;
    uint32_t track_count;
} tc_genre_rec;

typedef struct tc_artist_rec {
    uint32_t name_str;
    uint32_t search_str;
    uint32_t genre_id;
    uint32_t track_count;
    uint32_t album_count;
} tc_artist_rec;

typedef struct tc_album_rec {
    uint32_t title_str;
    uint32_t search_str;
    uint32_t artist_id;
    uint32_t genre_id;
    uint16_t year;
    uint32_t track_count;
    float rg_album_gain_db;
    float rg_album_peak;
} tc_album_rec;

typedef struct tc_track_rec {
    uint64_t track_id;
    uint32_t title_str;
    uint32_t artist_str;
    uint32_t path_str;
    uint32_t search_str;
    uint32_t genre_id;
    uint32_t artist_id;
    uint32_t album_id;
    uint16_t disc_num;
    uint16_t track_num;
    uint16_t year;
    uint8_t format;
    uint8_t flags;
    uint32_t duration_ms;
    uint32_t sample_rate;
    uint32_t channels;
    float rg_track_gain_db;
    float rg_track_peak;
    float mood_energy;
    float mood_brightness;
    uint64_t file_size;
    int64_t file_mtime_sec;
} tc_track_rec;

typedef struct tc_library {
    const uint8_t *buf;
    size_t size;
    int owns_mmap;
    int owns_heap;
    tc_mmap map;

    uint32_t genre_count;
    uint32_t artist_count;
    uint32_t album_count;
    uint32_t track_count;
    uint32_t genres_off;
    uint32_t artists_off;
    uint32_t albums_off;
    uint32_t tracks_off;
    uint32_t strings_off;
    uint32_t strings_size;
} tc_library;

/* Validates and opens a .tclib image from memory (no ownership taken). */
tc_status tc_library_open_buffer(const uint8_t *data, size_t size,
                                 tc_library *out);

/* Opens a .tclib file using mmap when available, else heap fallback. */
tc_status tc_library_open_file(const char *path, tc_library *out);
/* Open the generation named by the scanner's current file in a state directory. */
tc_status tc_library_open_current(const char *dir, tc_library *out);

void tc_library_close(tc_library *lib);

/* Returns pointer to NUL-terminated UTF-8 string or "" if invalid offset. */
const char *tc_library_str(const tc_library *lib, uint32_t str_off);

tc_status tc_library_get_genre(const tc_library *lib, uint32_t idx,
                               tc_genre_rec *out);
tc_status tc_library_get_artist(const tc_library *lib, uint32_t idx,
                                tc_artist_rec *out);
tc_status tc_library_get_album(const tc_library *lib, uint32_t idx,
                               tc_album_rec *out);
tc_status tc_library_get_track(const tc_library *lib, uint32_t idx,
                               tc_track_rec *out);

/* Builder used by mom and tests to serialize a valid .tclib file. */
typedef struct tc_library_builder {
    tc_genre_rec *genres;
    uint32_t genre_count, genre_cap;
    tc_artist_rec *artists;
    uint32_t artist_count, artist_cap;
    tc_album_rec *albums;
    uint32_t album_count, album_cap;
    tc_track_rec *tracks;
    uint32_t track_count, track_cap;
    char *strings;
    uint32_t strings_size, strings_cap;
} tc_library_builder;

tc_status tc_lib_builder_init(tc_library_builder *b);
void tc_lib_builder_free(tc_library_builder *b);
tc_status tc_lib_builder_intern(tc_library_builder *b, const char *s,
                                uint32_t *out_off);
tc_status tc_lib_builder_add_genre(tc_library_builder *b,
                                   const tc_genre_rec *rec, uint32_t *out_id);
tc_status tc_lib_builder_add_artist(tc_library_builder *b,
                                    const tc_artist_rec *rec, uint32_t *out_id);
tc_status tc_lib_builder_add_album(tc_library_builder *b,
                                   const tc_album_rec *rec, uint32_t *out_id);
tc_status tc_lib_builder_add_track(tc_library_builder *b,
                                   const tc_track_rec *rec);
tc_status tc_lib_builder_write_file(const tc_library_builder *b,
                                    const char *path);

#endif /* TC_LIBRARY_H */
