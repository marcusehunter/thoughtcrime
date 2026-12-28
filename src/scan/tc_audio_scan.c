/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "scan/tc_codec_file.h"
#include "platform/tc_platform.h"
#include "scan/tc_audio_scan.h"

#include "common/tc_library.h"
#include "common/tc_text.h"
#include "scan/tc_mood.h"

#include "dr_flac.h"
#include "dr_mp3.h"
#include "dr_wav.h"
#include "ebur128.h"
#include "opusfile.h"
#define OV_EXCLUDE_STATIC_CALLBACKS
#include "vorbis/vorbisfile.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int ext_eq_ci(const char *ext, const char *target) {
    while (*ext != '\0' && *target != '\0') {
        if (tolower((unsigned char)*ext) != tolower((unsigned char)*target)) {
            return 0;
        }
        ext++;
        target++;
    }
    return *ext == '\0' && *target == '\0';
}

uint8_t tc_detect_format_ext(const char *path) {
    const char *dot;
    if (path == NULL) return TC_FMT_UNKNOWN;
    dot = strrchr(path, '.');
    if (dot == NULL || dot[1] == '\0') return TC_FMT_UNKNOWN;
    dot++;
    if (ext_eq_ci(dot, "flac")) return TC_FMT_FLAC;
    if (ext_eq_ci(dot, "mp3"))  return TC_FMT_MP3;
    if (ext_eq_ci(dot, "ogg") || ext_eq_ci(dot, "oga")) return TC_FMT_VORBIS;
    if (ext_eq_ci(dot, "opus")) return TC_FMT_OPUS;
    if (ext_eq_ci(dot, "wav"))  return TC_FMT_WAV;
    return TC_FMT_UNKNOWN;
}

static uint32_t read_u32_le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void parse_vorbis_comment_line(const char *line, size_t len,
                                      tc_meta *meta) {
    const char *eq;
    char key[64];
    char val[TC_META_STR_CAP];
    size_t klen, vlen;

    if (line == NULL || len == 0) return;
    eq = (const char *)memchr(line, '=', len);
    if (eq == NULL) return;
    klen = (size_t)(eq - line);
    vlen = len - klen - 1u;
    if (klen == 0 || klen >= sizeof(key)) return;
    if (vlen >= sizeof(val)) vlen = sizeof(val) - 1u;
    memcpy(key, line, klen);
    key[klen] = '\0';
    memcpy(val, eq + 1, vlen);
    val[vlen] = '\0';
    tc_meta_apply_kv(meta, key, val);
}

/* --- Track ID hashing without tags --- */

static uint64_t hash_flac_audio(const uint8_t *data, size_t size) {
    size_t pos = 4u;
    if (size < 4u || memcmp(data, "fLaC", 4) != 0) {
        return tc_hash64_update(tc_hash64_init(), data, size);
    }
    while (pos + 4u <= size) {
        uint8_t is_last = (data[pos] & 0x80u) != 0;
        uint32_t blen = ((uint32_t)data[pos + 1] << 16) |
                        ((uint32_t)data[pos + 2] << 8) |
                        (uint32_t)data[pos + 3];
        pos += 4u;
        if (blen > size - pos) {
            return tc_hash64_init();
        }
        pos += blen;
        if (is_last) break;
    }
    return tc_hash64_update(tc_hash64_init(), data + pos, size - pos);
}

static uint64_t hash_wav_audio(const uint8_t *data, size_t size) {
    size_t pos = 12u;
    if (size < 12u || memcmp(data, "RIFF", 4) != 0 ||
        memcmp(data + 8, "WAVE", 4) != 0) {
        return tc_hash64_update(tc_hash64_init(), data, size);
    }
    while (pos + 8u <= size) {
        uint32_t clen = read_u32_le(data + pos + 4);
        size_t payload = pos + 8u;
        if (clen > size - payload) break;
        if (memcmp(data + pos, "data", 4) == 0) {
            return tc_hash64_update(tc_hash64_init(), data + payload, clen);
        }
        pos = payload + clen + (clen & 1u);
    }
    return tc_hash64_update(tc_hash64_init(), data, size);
}

static uint64_t hash_ogg_audio(const uint8_t *data, size_t size) {
    /*
     * Hash Ogg page payloads skipping the initial header pages (packet 0=BOS,
     * packet 1=comment header) so tag edits do not alter the Track ID.
     */
    uint64_t h = tc_hash64_init();
    size_t pos = 0;
    uint32_t page_idx = 0;
    while (pos + 27u <= size && memcmp(data + pos, "OggS", 4) == 0) {
        uint8_t nseg = data[pos + 26];
        size_t seg_end = pos + 27u + nseg;
        size_t body_len = 0;
        uint8_t i;
        if (seg_end > size) break;
        for (i = 0; i < nseg; i++) {
            body_len += data[pos + 27u + i];
        }
        if (body_len > size - seg_end) break;
        if (page_idx >= 2u) {
            h = tc_hash64_update(h, data + seg_end, body_len);
        }
        pos = seg_end + body_len;
        page_idx++;
    }
    return h;
}

static void parse_wav_info_chunks(const uint8_t *data, size_t size,
                                  tc_meta *meta) {
    size_t pos = 12u;
    if (size < 12u || memcmp(data, "RIFF", 4) != 0 ||
        memcmp(data + 8, "WAVE", 4) != 0) {
        return;
    }
    while (pos + 8u <= size) {
        uint32_t clen = read_u32_le(data + pos + 4);
        size_t payload = pos + 8u;
        if (clen > size - payload) break;
        if (memcmp(data + pos, "LIST", 4) == 0 && clen >= 4u &&
            memcmp(data + payload, "INFO", 4) == 0) {
            size_t sub = payload + 4u;
            size_t end = payload + clen;
            while (sub + 8u <= end) {
                uint32_t slen = read_u32_le(data + sub + 4);
                size_t spay = sub + 8u;
                char val[TC_META_STR_CAP];
                if (slen > end - spay) break;
                {
                    size_t copy = slen < sizeof(val) - 1u ? slen : sizeof(val) - 1u;
                    memcpy(val, data + spay, copy);
                    val[copy] = '\0';
                }
                if (memcmp(data + sub, "INAM", 4) == 0) tc_meta_apply_kv(meta, "TITLE", val);
                else if (memcmp(data + sub, "IART", 4) == 0) tc_meta_apply_kv(meta, "ARTIST", val);
                else if (memcmp(data + sub, "IPRD", 4) == 0) tc_meta_apply_kv(meta, "ALBUM", val);
                else if (memcmp(data + sub, "IGNR", 4) == 0) tc_meta_apply_kv(meta, "GENRE", val);
                else if (memcmp(data + sub, "ICRD", 4) == 0) tc_meta_apply_kv(meta, "YEAR", val);
                sub = spay + slen + (slen & 1u);
            }
        }
        pos = payload + clen + (clen & 1u);
    }
}

/* --- EBU R128 + mood accumulation --- */

typedef struct tc_analysis {
    ebur128_state *ebur;
    tc_mood_state mood;
    float peak;
    uint64_t frames;
    uint32_t sample_rate;
    uint32_t channels;
} tc_analysis;

static int analysis_init(tc_analysis *a, uint32_t sr, uint32_t ch) {
    memset(a, 0, sizeof(*a));
    if (sr == 0 || ch == 0 || ch > 8u) return 0;
    a->sample_rate = sr;
    a->channels = ch;
    a->ebur = ebur128_init(ch, sr, EBUR128_MODE_I | EBUR128_MODE_SAMPLE_PEAK);
    if (a->ebur == NULL) return 0;
    tc_mood_init(&a->mood, sr, ch);
    return 1;
}

static void analysis_feed(tc_analysis *a, const float *pcm, size_t frames) {
    size_t i, n = frames * a->channels;
    if (frames == 0) return;
    (void)ebur128_add_frames_float(a->ebur, pcm, frames);
    tc_mood_feed_f32(&a->mood, pcm, frames);
    for (i = 0; i < n; i++) {
        float v = fabsf(pcm[i]);
        if (v > a->peak) a->peak = v;
    }
    a->frames += frames;
}

static void analysis_finish(tc_analysis *a, tc_meta *meta) {
    double lufs = -18.0;
    if (a->ebur != NULL) {
        if (ebur128_loudness_global(a->ebur, &lufs) != EBUR128_SUCCESS ||
            !isfinite(lufs)) {
            lufs = -18.0;
        }
        ebur128_destroy(&a->ebur);
    }
    tc_mood_finish(&a->mood, (float)lufs, &meta->mood_energy,
                   &meta->mood_brightness);
    meta->sample_rate = a->sample_rate;
    meta->channels = a->channels;
    if (a->sample_rate > 0) {
        meta->duration_ms = (uint32_t)((a->frames * 1000ULL) / a->sample_rate);
    }
    if (!meta->has_rg_track) {
        meta->rg_track_gain_db = (float)(-18.0 - lufs);
        meta->rg_track_peak = a->peak;
        meta->has_rg_track = 1;
    } else if (meta->rg_track_peak <= 0.0f) {
        meta->rg_track_peak = a->peak;
    }
}

/* --- FLAC --- */

static void on_flac_meta(void *userdata, drflac_metadata *pMeta) {
    tc_meta *meta = (tc_meta *)userdata;
    if (pMeta->type == DRFLAC_METADATA_BLOCK_TYPE_VORBIS_COMMENT) {
        drflac_vorbis_comment_iterator it;
        drflac_uint32 len = 0;
        const char *str;
        drflac_init_vorbis_comment_iterator(
            &it, pMeta->data.vorbis_comment.commentCount,
            pMeta->data.vorbis_comment.pComments);
        while ((str = drflac_next_vorbis_comment(&it, &len)) != NULL) {
            parse_vorbis_comment_line(str, (size_t)len, meta);
        }
    }
}

static tc_status scan_flac(const uint8_t *data, size_t size, tc_meta *meta) {
    drflac *flac = drflac_open_memory_with_metadata(data, size, on_flac_meta,
                                                    meta, NULL);
    tc_analysis a;
    float buf[1024 * 8];
    if (flac == NULL) return TC_ERR_INVALID;
    if (!analysis_init(&a, flac->sampleRate, flac->channels)) {
        drflac_close(flac);
        return TC_ERR_INVALID;
    }
    for (;;) {
        drflac_uint64 n = drflac_read_pcm_frames_f32(flac, 1024, buf);
        if (n == 0) break;
        analysis_feed(&a, buf, (size_t)n);
    }
    drflac_close(flac);
    analysis_finish(&a, meta);
    meta->track_id = hash_flac_audio(data, size);
    return TC_OK;
}

/* --- MP3 --- */

static tc_status scan_mp3(const uint8_t *data, size_t size, tc_meta *meta) {
    size_t audio_off = 0, audio_end = size;
    drmp3 mp3;
    tc_analysis a;
    float buf[1024 * 8];

    tc_id3_parse(data, size, meta, &audio_off, &audio_end);
    if (audio_end <= audio_off) return TC_ERR_INVALID;
    if (!drmp3_init_memory(&mp3, data + audio_off, audio_end - audio_off, NULL)) {
        return TC_ERR_INVALID;
    }
    if (!analysis_init(&a, mp3.sampleRate, mp3.channels)) {
        drmp3_uninit(&mp3);
        return TC_ERR_INVALID;
    }
    for (;;) {
        drmp3_uint64 n = drmp3_read_pcm_frames_f32(&mp3, 1024, buf);
        if (n == 0) break;
        analysis_feed(&a, buf, (size_t)n);
    }
    drmp3_uninit(&mp3);
    analysis_finish(&a, meta);
    meta->track_id = tc_hash64_update(tc_hash64_init(), data + audio_off,
                                      audio_end - audio_off);
    return TC_OK;
}

/* --- WAV --- */

static tc_status scan_wav(const uint8_t *data, size_t size, tc_meta *meta) {
    drwav wav;
    tc_analysis a;
    float buf[1024 * 8];

    parse_wav_info_chunks(data, size, meta);
    if (!drwav_init_memory(&wav, data, size, NULL)) {
        return TC_ERR_INVALID;
    }
    if (!analysis_init(&a, wav.sampleRate, wav.channels)) {
        drwav_uninit(&wav);
        return TC_ERR_INVALID;
    }
    for (;;) {
        drwav_uint64 n = drwav_read_pcm_frames_f32(&wav, 1024, buf);
        if (n == 0) break;
        analysis_feed(&a, buf, (size_t)n);
    }
    drwav_uninit(&wav);
    analysis_finish(&a, meta);
    meta->track_id = hash_wav_audio(data, size);
    return TC_OK;
}

/* --- Ogg Vorbis --- */

static tc_status scan_vorbis(const uint8_t *data, size_t size,
                             const char *path, tc_meta *meta) {
    OggVorbis_File vf;
    vorbis_info *vi;
    vorbis_comment *vc;
    tc_analysis a;
    int bitstream = 0;

    FILE *input = tc_file_open(path, "rb");
    if (input == NULL) return TC_ERR_INVALID;
    if (ov_open(input, &vf, NULL, 0) != 0) {
        fclose(input);
        return TC_ERR_INVALID;
    }
    vi = ov_info(&vf, -1);
    if (vi == NULL || vi->rate <= 0 || vi->channels <= 0 || vi->channels > 8 ||
        !analysis_init(&a, (uint32_t)vi->rate, (uint32_t)vi->channels)) {
        ov_clear(&vf);
        return TC_ERR_INVALID;
    }
    vc = ov_comment(&vf, -1);
    if (vc != NULL) {
        int i;
        for (i = 0; i < vc->comments; i++) {
            parse_vorbis_comment_line(vc->user_comments[i],
                                      (size_t)vc->comment_lengths[i], meta);
        }
    }
    for (;;) {
        float **pcm = NULL;
        long samples = ov_read_float(&vf, &pcm, 1024, &bitstream);
        if (samples < 0) {
            continue;
        }
        if (samples == 0) break;
        vi = ov_info(&vf, bitstream);
        if (vi == NULL || vi->channels != (int)a.channels ||
            vi->rate != (long)a.sample_rate) {
            ebur128_destroy(&a.ebur);
            ov_clear(&vf);
            return TC_ERR_INVALID;
        }
        {
            float inter[1024 * 8];
            long s;
            int c;
            for (s = 0; s < samples; s++) {
                for (c = 0; c < vi->channels; c++) {
                    inter[s * vi->channels + c] = pcm[c][s];
                }
            }
            analysis_feed(&a, inter, (size_t)samples);
        }
    }
    ov_clear(&vf);
    analysis_finish(&a, meta);
    meta->track_id = hash_ogg_audio(data, size);
    return TC_OK;
}

/* --- Opus --- */

static tc_status scan_opus(const uint8_t *data, size_t size,
                           const char *path, tc_meta *meta) {
    int err = 0;
    OggOpusFile *of = tc_opus_open(path, &err);
    const OpusHead *head;
    const OpusTags *tags;
    tc_analysis a;
    float buf[960 * 8];
    float header_gain_db = 0.0f;

    if (of == NULL) {
        return TC_ERR_INVALID;
    }
    head = op_head(of, -1);
    if (head == NULL || head->channel_count <= 0 || head->channel_count > 8) {
        op_free(of);
        return TC_ERR_INVALID;
    }
    header_gain_db = (float)head->output_gain / 256.0f;
    if (!analysis_init(&a, 48000u, (uint32_t)head->channel_count)) {
        op_free(of);
        return TC_ERR_INVALID;
    }
    tags = op_tags(of, -1);
    if (tags != NULL) {
        int i;
        for (i = 0; i < tags->comments; i++) {
            parse_vorbis_comment_line(tags->user_comments[i],
                                      (size_t)tags->comment_lengths[i], meta);
        }
    }
    /* Apply Opus header output gain on top of R128 tags (spec requirement). */
    if (meta->has_rg_track) {
        meta->rg_track_gain_db += header_gain_db;
    }
    if (meta->has_rg_album) {
        meta->rg_album_gain_db += header_gain_db;
    }
    for (;;) {
        int n = op_read_float(of, buf, (int)(sizeof(buf) / sizeof(buf[0])), NULL);
        if (n < 0) continue;
        if (n == 0) break;
        analysis_feed(&a, buf, (size_t)n);
    }
    op_free(of);
    analysis_finish(&a, meta);
    meta->track_id = hash_ogg_audio(data, size);
    return TC_OK;
}

tc_status tc_scan_memory(const uint8_t *data, size_t size, uint8_t format, tc_meta *out_meta) {
    tc_status st;
    if (!data || !size || !out_meta) return TC_ERR_INVALID;
    tc_meta_init(out_meta);
    out_meta->format = format;
    switch (format) {
    case TC_FMT_FLAC: st = scan_flac(data, size, out_meta); break;
    case TC_FMT_MP3: st = scan_mp3(data, size, out_meta); break;
    case TC_FMT_WAV: st = scan_wav(data, size, out_meta); break;
    default: return TC_ERR_UNSUPPORTED;
    }
    if (st == TC_OK) tc_meta_apply_defaults(out_meta);
    return st;
}

tc_status tc_scan_file(const char *path, tc_meta *out_meta) {
    uint8_t fmt;
    tc_mmap map;
    uint8_t *heap = NULL;
    const uint8_t *data = NULL;
    size_t size = 0;
    int used_mmap = 0;
    tc_status st;

    if (path == NULL || out_meta == NULL) {
        return TC_ERR_INVALID;
    }
    tc_meta_init(out_meta);
    fmt = tc_detect_format_ext(path);
    if (fmt == TC_FMT_UNKNOWN) {
        return TC_ERR_UNSUPPORTED;
    }
    out_meta->format = fmt;

    st = tc_mmap_open_ro(path, &map);
    if (st == TC_OK) {
        data = map.data;
        size = map.size;
        used_mmap = 1;
    } else if (st == TC_ERR_UNSUPPORTED) {
        FILE *fp = tc_file_open(path, "rb");
        long fsize;
        if (fp == NULL) return TC_ERR_NOT_FOUND;
        if (fseek(fp, 0, SEEK_END) != 0 || (fsize = ftell(fp)) < 0 ||
            fseek(fp, 0, SEEK_SET) != 0) {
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
        data = heap;
        size = (size_t)fsize;
    } else {
        return st;
    }

    if (size == 0) {
        st = TC_ERR_INVALID;
    } else {
        switch (fmt) {
        case TC_FMT_FLAC:   st = scan_flac(data, size, out_meta); break;
        case TC_FMT_MP3:    st = scan_mp3(data, size, out_meta); break;
        case TC_FMT_WAV:    st = scan_wav(data, size, out_meta); break;
        case TC_FMT_VORBIS: st = scan_vorbis(data, size, path, out_meta); break;
        case TC_FMT_OPUS:   st = scan_opus(data, size, path, out_meta); break;
        default:            st = TC_ERR_UNSUPPORTED; break;
        }
    }

    if (used_mmap) tc_mmap_close(&map);
    free(heap);
    if (st == TC_OK) {
        tc_meta_apply_defaults(out_meta);
    }
    return st;
}
