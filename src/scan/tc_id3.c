/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "tc_id3.h"

#include <ctype.h>
#include <errno.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void copy_str(char *dst, size_t cap, const char *src) {
    size_t len;
    if (dst == NULL || cap == 0) return;
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    while (*src == ' ' || *src == '\t' || *src == '\r' || *src == '\n') src++;
    len = strlen(src);
    while (len > 0 && (src[len - 1] == ' ' || src[len - 1] == '\t' ||
                       src[len - 1] == '\r' || src[len - 1] == '\n')) {
        len--;
    }
    if (len >= cap) len = cap - 1;
    memcpy(dst, src, len);
    dst[len] = '\0';
}

static int str_eq_ci(const char *a, const char *b) {
    while (*a != '\0' && *b != '\0') {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return 0;
        }
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

void tc_meta_init(tc_meta *m) {
    if (m == NULL) return;
    memset(m, 0, sizeof(*m));
}

void tc_meta_apply_defaults(tc_meta *m) {
    if (m == NULL) return;
    if (m->title[0] == '\0') copy_str(m->title, sizeof(m->title), "Unknown");
    if (m->artist[0] == '\0') copy_str(m->artist, sizeof(m->artist), "Unknown");
    if (m->album_artist[0] == '\0') {
        copy_str(m->album_artist, sizeof(m->album_artist), m->artist);
    }
    if (m->album[0] == '\0') copy_str(m->album, sizeof(m->album), "Unknown");
    if (m->genre[0] == '\0') copy_str(m->genre, sizeof(m->genre), "Unknown");
}

int tc_parse_float_value(const char *s, float *out_val) {
    char *end = NULL;
    double v;
    if (s == NULL || out_val == NULL) return 0;
    while (*s == ' ' || *s == '\t') s++;
    errno = 0;
    v = strtod(s, &end);
    if (errno == ERANGE || end == s || !isfinite(v) || v < -FLT_MAX || v > FLT_MAX) return 0;
    *out_val = (float)v;
    return 1;
}

int tc_parse_db_value(const char *s, float *out_db) {
    return tc_parse_float_value(s, out_db);
}

int tc_parse_num_pair(const char *s, uint16_t *out_num) {
    unsigned long v;
    char *end = NULL;
    if (s == NULL || out_num == NULL) return 0;
    while (*s == ' ' || *s == '\t') s++;
    if (!isdigit((unsigned char)*s)) return 0;
    v = strtoul(s, &end, 10);
    if (end == s || v > 65535ul) return 0;
    *out_num = (uint16_t)v;
    return 1;
}

void tc_meta_apply_kv(tc_meta *m, const char *key, const char *val) {
    float f = 0.0f;
    uint16_t n = 0;

    if (m == NULL || key == NULL || val == NULL || val[0] == '\0') {
        return;
    }

    if (str_eq_ci(key, "TITLE")) {
        copy_str(m->title, sizeof(m->title), val);
    } else if (str_eq_ci(key, "ARTIST")) {
        copy_str(m->artist, sizeof(m->artist), val);
    } else if (str_eq_ci(key, "ALBUMARTIST") || str_eq_ci(key, "ALBUM ARTIST")) {
        copy_str(m->album_artist, sizeof(m->album_artist), val);
    } else if (str_eq_ci(key, "ALBUM")) {
        copy_str(m->album, sizeof(m->album), val);
    } else if (str_eq_ci(key, "GENRE")) {
        copy_str(m->genre, sizeof(m->genre), val);
    } else if (str_eq_ci(key, "TRACKNUMBER") || str_eq_ci(key, "TRACK")) {
        if (tc_parse_num_pair(val, &n)) m->track_num = n;
    } else if (str_eq_ci(key, "DISCNUMBER") || str_eq_ci(key, "DISC")) {
        if (tc_parse_num_pair(val, &n)) m->disc_num = n;
    } else if (str_eq_ci(key, "DATE") || str_eq_ci(key, "YEAR")) {
        if (tc_parse_num_pair(val, &n) && n >= 1000 && n <= 3000) m->year = n;
    } else if (str_eq_ci(key, "REPLAYGAIN_TRACK_GAIN")) {
        if (tc_parse_db_value(val, &f)) {
            m->has_rg_track = 1;
            m->rg_track_gain_db = f;
            m->rg_from_tag = 1;
        }
    } else if (str_eq_ci(key, "REPLAYGAIN_TRACK_PEAK")) {
        if (tc_parse_float_value(val, &f) && f >= 0.0f) {
            m->rg_track_peak = f;
        }
    } else if (str_eq_ci(key, "REPLAYGAIN_ALBUM_GAIN")) {
        if (tc_parse_db_value(val, &f)) {
            m->has_rg_album = 1;
            m->rg_album_gain_db = f;
            m->rg_from_tag = 1;
        }
    } else if (str_eq_ci(key, "REPLAYGAIN_ALBUM_PEAK")) {
        if (tc_parse_float_value(val, &f) && f >= 0.0f) {
            m->rg_album_peak = f;
        }
    } else if (str_eq_ci(key, "R128_TRACK_GAIN")) {
        /* Opus R128 tags: Q7.8 dB relative to -23 LUFS -> +5 dB for -18 LUFS. */
        if (tc_parse_float_value(val, &f)) {
            m->has_rg_track = 1;
            m->rg_track_gain_db = (f / 256.0f) + 5.0f;
            m->rg_from_tag = 1;
        }
    } else if (str_eq_ci(key, "R128_ALBUM_GAIN")) {
        if (tc_parse_float_value(val, &f)) {
            m->has_rg_album = 1;
            m->rg_album_gain_db = (f / 256.0f) + 5.0f;
            m->rg_from_tag = 1;
        }
    }
}

static uint32_t read_u32_be(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static uint32_t read_synchsafe(const uint8_t *p) {
    return ((uint32_t)(p[0] & 0x7Fu) << 21) |
           ((uint32_t)(p[1] & 0x7Fu) << 14) |
           ((uint32_t)(p[2] & 0x7Fu) << 7) |
           (uint32_t)(p[3] & 0x7Fu);
}

static void decode_id3_text(const uint8_t *payload, size_t len,
                            char *out, size_t out_cap) {
    uint8_t enc;
    size_t i, o = 0;

    if (out == NULL || out_cap == 0) return;
    out[0] = '\0';
    if (payload == NULL || len == 0) return;

    enc = payload[0];
    if (enc == 0 || enc == 3) {
        /* ISO-8859-1 / UTF-8 */
        for (i = 1; i < len && payload[i] != '\0' && o + 1 < out_cap; i++) {
            out[o++] = (char)payload[i];
        }
        out[o] = '\0';
    } else if ((enc == 1 || enc == 2) && len >= 3) {
        /* Simple UTF-16 BMP decode to UTF-8. */
        int le = (enc == 1 && payload[1] == 0xFF && payload[2] == 0xFE);
        size_t start = (enc == 1) ? 3u : 1u;
        for (i = start; i + 1 < len && o + 1 < out_cap; i += 2) {
            uint16_t ch = le ? (uint16_t)(payload[i] | ((uint16_t)payload[i + 1] << 8))
                             : (uint16_t)(((uint16_t)payload[i] << 8) | payload[i + 1]);
            if (ch == 0) break;
            if (ch < 0x80) {
                out[o++] = (char)ch;
            } else if (ch < 0x800 && o + 2 < out_cap) {
                out[o++] = (char)(0xC0 | (ch >> 6));
                out[o++] = (char)(0x80 | (ch & 0x3F));
            } else if (o + 3 < out_cap) {
                out[o++] = (char)(0xE0 | (ch >> 12));
                out[o++] = (char)(0x80 | ((ch >> 6) & 0x3F));
                out[o++] = (char)(0x80 | (ch & 0x3F));
            } else {
                break;
            }
        }
        out[o] = '\0';
    }
}

static void parse_txxx(const uint8_t *payload, size_t len, tc_meta *meta) {
    char desc[128];
    char val[TC_META_STR_CAP];
    size_t i;

    if (len < 2) return;
    if (payload[0] == 0 || payload[0] == 3) {
        size_t o = 0;
        for (i = 1; i < len && payload[i] != '\0'; i++) {
            if (o + 1 < sizeof(desc)) desc[o++] = (char)payload[i];
        }
        desc[o] = '\0';
        if (i + 1 >= len) return;
        o = 0;
        for (i = i + 1; i < len && payload[i] != '\0' && o + 1 < sizeof(val); i++) {
            val[o++] = (char)payload[i];
        }
        val[o] = '\0';
        tc_meta_apply_kv(meta, desc, val);
    }
}

static void handle_id3v2_frame(const char id[4], const uint8_t *payload,
                               size_t len, tc_meta *meta) {
    char txt[TC_META_STR_CAP];
    if (len == 0) return;
    if (memcmp(id, "TXXX", 4) == 0) {
        parse_txxx(payload, len, meta);
        return;
    }
    decode_id3_text(payload, len, txt, sizeof(txt));
    if (txt[0] == '\0') return;
    if (memcmp(id, "TIT2", 4) == 0) tc_meta_apply_kv(meta, "TITLE", txt);
    else if (memcmp(id, "TPE1", 4) == 0) tc_meta_apply_kv(meta, "ARTIST", txt);
    else if (memcmp(id, "TPE2", 4) == 0) tc_meta_apply_kv(meta, "ALBUMARTIST", txt);
    else if (memcmp(id, "TALB", 4) == 0) tc_meta_apply_kv(meta, "ALBUM", txt);
    else if (memcmp(id, "TCON", 4) == 0) tc_meta_apply_kv(meta, "GENRE", txt);
    else if (memcmp(id, "TRCK", 4) == 0) tc_meta_apply_kv(meta, "TRACKNUMBER", txt);
    else if (memcmp(id, "TPOS", 4) == 0) tc_meta_apply_kv(meta, "DISCNUMBER", txt);
    else if (memcmp(id, "TYER", 4) == 0 || memcmp(id, "TDRC", 4) == 0) {
        tc_meta_apply_kv(meta, "YEAR", txt);
    }
}

static void parse_id3v1(const uint8_t *tag, tc_meta *meta) {
    char buf[31];
    if (meta->title[0] == '\0') {
        memcpy(buf, tag + 3, 30); buf[30] = '\0';
        tc_meta_apply_kv(meta, "TITLE", buf);
    }
    if (meta->artist[0] == '\0') {
        memcpy(buf, tag + 33, 30); buf[30] = '\0';
        tc_meta_apply_kv(meta, "ARTIST", buf);
    }
    if (meta->album[0] == '\0') {
        memcpy(buf, tag + 63, 30); buf[30] = '\0';
        tc_meta_apply_kv(meta, "ALBUM", buf);
    }
    if (meta->year == 0) {
        char yr[5];
        memcpy(yr, tag + 93, 4); yr[4] = '\0';
        tc_meta_apply_kv(meta, "YEAR", yr);
    }
    if (meta->track_num == 0 && tag[125] == 0 && tag[126] != 0) {
        meta->track_num = (uint16_t)tag[126];
    }
}

void tc_id3_parse(const uint8_t *data, size_t size, tc_meta *meta,
                  size_t *out_audio_off, size_t *out_audio_end) {
    size_t audio_off = 0;
    size_t audio_end = size;

    if (out_audio_off != NULL) *out_audio_off = 0;
    if (out_audio_end != NULL) *out_audio_end = size;
    if (data == NULL || meta == NULL) return;

    /* ID3v2 header at start of file. */
    if (size >= 10 && memcmp(data, "ID3", 3) == 0 &&
        data[3] >= 2 && data[3] <= 4 &&
        (data[6] & 0x80) == 0 && (data[7] & 0x80) == 0 &&
        (data[8] & 0x80) == 0 && (data[9] & 0x80) == 0) {
        uint8_t ver = data[3];
        uint32_t tag_size = read_synchsafe(data + 6);
        size_t tag_end = 10u + (size_t)tag_size;
        if (tag_end <= size) {
            size_t pos = 10u;
            audio_off = tag_end;
            while (ver >= 3 && pos + 10u <= tag_end) {
                char fid[4];
                uint32_t fsize;
                if (data[pos] == 0) break; /* padding */
                memcpy(fid, data + pos, 4);
                fsize = (ver == 4) ? read_synchsafe(data + pos + 4)
                                   : read_u32_be(data + pos + 4);
                pos += 10u;
                if (fsize == 0 || fsize > tag_end - pos) break;
                handle_id3v2_frame(fid, data + pos, fsize, meta);
                pos += fsize;
            }
        }
    }

    /* ID3v1 footer at end of file. */
    if (audio_end >= audio_off + 128u &&
        memcmp(data + audio_end - 128u, "TAG", 3) == 0) {
        parse_id3v1(data + audio_end - 128u, meta);
        audio_end -= 128u;
    }

    if (out_audio_off != NULL) *out_audio_off = audio_off;
    if (out_audio_end != NULL) *out_audio_end = audio_end;
}
