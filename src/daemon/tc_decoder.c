/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "scan/tc_codec_file.h"
#include "platform/tc_platform.h"
#include "daemon/tc_decoder.h"

#include "common/tc_library.h"
#include "scan/tc_audio_scan.h"
#include "scan/tc_id3.h"

#include "dr_flac.h"
#include "dr_mp3.h"
#include "dr_wav.h"
#include "opusfile.h"
#define OV_EXCLUDE_STATIC_CALLBACKS
#include "vorbis/vorbisfile.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct dec_flac {
    drflac *flac;
} dec_flac;

typedef struct dec_wav {
    drwav wav;
} dec_wav;

typedef struct dec_mp3 {
    drmp3 mp3;
    uint32_t delay_remaining;
    uint64_t total_limit; /* 0 if unknown */
} dec_mp3;

typedef struct dec_vorbis {
    OggVorbis_File vf;
    int bitstream;
    float *scratch;
    size_t scratch_frames;
    size_t scratch_pos;
} dec_vorbis;

typedef struct dec_opus {
    OggOpusFile *of;
} dec_opus;

static uint32_t read_u32_be(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

/* Parse optional Xing/Info + LAME gapless delay & padding from first MP3 frame. */
static void parse_lame_gapless(const uint8_t *data, size_t size,
                               uint32_t *out_delay, uint32_t *out_padding) {
    size_t i;
    *out_delay = 0;
    *out_padding = 0;
    /* Search the first 4 KB for "Xing" or "Info" tag followed by "LAME". */
    if (size < 160u) return;
    {
        size_t limit = (size < 4096u) ? size : 4096u;
        for (i = 0; i + 40u < limit; i++) {
            if ((memcmp(data + i, "Xing", 4) == 0 ||
                 memcmp(data + i, "Info", 4) == 0) &&
                i + 156u <= size) {
                uint32_t flags = read_u32_be(data + i + 4);
                size_t off = i + 8u;
                if (flags & 0x1u) off += 4u; /* frames */
                if (flags & 0x2u) off += 4u; /* bytes */
                if (flags & 0x4u) off += 100u; /* TOC */
                if (flags & 0x8u) off += 4u; /* quality */
                /* LAME header starts with "LAME" / "Lavf" / "Lavc", delay+padding at +21 (24 bits). */
                if (off + 24u <= size &&
                    (memcmp(data + off, "LAME", 4) == 0 ||
                     memcmp(data + off, "Lavf", 4) == 0 ||
                     memcmp(data + off, "Lavc", 4) == 0)) {
                    uint32_t b0 = data[off + 21];
                    uint32_t b1 = data[off + 22];
                    uint32_t b2 = data[off + 23];
                    *out_delay = (b0 << 4) | (b1 >> 4);
                    *out_padding = ((b1 & 0x0Fu) << 8) | b2;
                }
                return;
            }
        }
    }
}

tc_status tc_decoder_open(tc_decoder *dec, const char *path) {
    uint8_t fmt;
    tc_status st;

    if (dec == NULL || path == NULL) return TC_ERR_INVALID;
    memset(dec, 0, sizeof(*dec));
    fmt = tc_detect_format_ext(path);
    if (fmt == TC_FMT_UNKNOWN) return TC_ERR_UNSUPPORTED;
    dec->format = fmt;

    if (fmt == TC_FMT_VORBIS) {
        dec_vorbis *v = (dec_vorbis *)calloc(1, sizeof(*v));
        vorbis_info *vi;
        ogg_int64_t total;
        if (v == NULL) return TC_ERR_NO_MEMORY;
        FILE *input = tc_file_open(path, "rb");
        if (input == NULL) {
            free(v);
            return TC_ERR_INVALID;
        }
        if (ov_open(input, &v->vf, NULL, 0) != 0) {
            fclose(input);
            free(v);
            return TC_ERR_INVALID;
        }
        vi = ov_info(&v->vf, -1);
        if (vi == NULL || vi->rate <= 0 || vi->channels <= 0 || vi->channels > 8) {
            ov_clear(&v->vf);
            free(v);
            return TC_ERR_INVALID;
        }
        dec->sample_rate = (uint32_t)vi->rate;
        dec->channels = (uint32_t)vi->channels;
        total = ov_pcm_total(&v->vf, -1);
        dec->total_frames = (total > 0) ? (uint64_t)total : 0u;
        dec->impl = v;
        return TC_OK;
    }

    if (fmt == TC_FMT_OPUS) {
        int err = 0;
        dec_opus *o = (dec_opus *)calloc(1, sizeof(*o));
        const OpusHead *head;
        ogg_int64_t total;
        if (o == NULL) return TC_ERR_NO_MEMORY;
        o->of = tc_opus_open(path, &err);
        if (o->of == NULL) {
            free(o);
            return TC_ERR_INVALID;
        }
        head = op_head(o->of, -1);
        if (head == NULL || head->channel_count <= 0 || head->channel_count > 8) {
            op_free(o->of);
            free(o);
            return TC_ERR_INVALID;
        }
        /* opusfile automatically trims pre-skip and end padding at 48 kHz. */
        dec->sample_rate = 48000u;
        dec->channels = (uint32_t)head->channel_count;
        dec->trim_delay = (uint32_t)head->pre_skip;
        total = op_pcm_total(o->of, -1);
        dec->total_frames = (total > 0) ? (uint64_t)total : 0u;
        dec->impl = o;
        return TC_OK;
    }

    /* Map (or read) file for dr_libs decoders. */
    {
        const uint8_t *data = NULL;
        size_t size = 0;
        st = tc_mmap_open_ro(path, &dec->map);
        if (st == TC_OK) {
            dec->owns_mmap = 1;
            data = dec->map.data;
            size = dec->map.size;
        } else if (st == TC_ERR_UNSUPPORTED) {
            FILE *fp = tc_file_open(path, "rb");
            long fsize;
            if (fp == NULL) return TC_ERR_NOT_FOUND;
            if (fseek(fp, 0, SEEK_END) != 0 || (fsize = ftell(fp)) < 0 ||
                fseek(fp, 0, SEEK_SET) != 0) {
                fclose(fp);
                return TC_ERR_IO;
            }
            dec->file_buf = (uint8_t *)malloc((size_t)fsize);
            if (dec->file_buf == NULL) {
                fclose(fp);
                return TC_ERR_NO_MEMORY;
            }
            if (fsize > 0 && fread(dec->file_buf, 1, (size_t)fsize, fp) != (size_t)fsize) {
                fclose(fp);
                tc_decoder_close(dec);
                return TC_ERR_IO;
            }
            fclose(fp);
            data = dec->file_buf;
            size = (size_t)fsize;
        } else {
            return st;
        }

        if (fmt == TC_FMT_WAV) {
            dec_wav *w = (dec_wav *)calloc(1, sizeof(*w));
            if (w == NULL) { tc_decoder_close(dec); return TC_ERR_NO_MEMORY; }
            if (!drwav_init_memory(&w->wav, data, size, NULL)) {
                free(w);
                tc_decoder_close(dec);
                return TC_ERR_INVALID;
            }
            if (w->wav.channels == 0 || w->wav.channels > 8 || w->wav.sampleRate == 0) {
                drwav_uninit(&w->wav);
                free(w);
                tc_decoder_close(dec);
                return TC_ERR_INVALID;
            }
            dec->sample_rate = w->wav.sampleRate;
            dec->channels = w->wav.channels;
            dec->total_frames = w->wav.totalPCMFrameCount;
            dec->impl = w;
            return TC_OK;
        }

        if (fmt == TC_FMT_FLAC) {
            dec_flac *f = (dec_flac *)calloc(1, sizeof(*f));
            if (f == NULL) { tc_decoder_close(dec); return TC_ERR_NO_MEMORY; }
            f->flac = drflac_open_memory(data, size, NULL);
            if (f->flac == NULL) {
                free(f);
                tc_decoder_close(dec);
                return TC_ERR_INVALID;
            }
            if (f->flac->channels == 0 || f->flac->channels > 8 || f->flac->sampleRate == 0) {
                drflac_close(f->flac);
                free(f);
                tc_decoder_close(dec);
                return TC_ERR_INVALID;
            }
            dec->sample_rate = f->flac->sampleRate;
            dec->channels = f->flac->channels;
            dec->total_frames = f->flac->totalPCMFrameCount;
            dec->impl = f;
            return TC_OK;
        }

        if (fmt == TC_FMT_MP3) {
            tc_meta tmp_meta;
            size_t aoff = 0, aend = size;
            dec_mp3 *m = (dec_mp3 *)calloc(1, sizeof(*m));
            if (m == NULL) { tc_decoder_close(dec); return TC_ERR_NO_MEMORY; }
            tc_meta_init(&tmp_meta);
            tc_id3_parse(data, size, &tmp_meta, &aoff, &aend);
            if (aend <= aoff ||
                !drmp3_init_memory(&m->mp3, data + aoff, aend - aoff, NULL)) {
                free(m);
                tc_decoder_close(dec);
                return TC_ERR_INVALID;
            }
            parse_lame_gapless(data + aoff, aend - aoff,
                               &dec->trim_delay, &dec->trim_padding);
            /* Standard decoder delay offset (529) added when LAME header present. */
            if (dec->trim_delay > 0) dec->trim_delay += 529u;
            m->delay_remaining = dec->trim_delay;
            dec->sample_rate = m->mp3.sampleRate;
            dec->channels = m->mp3.channels;
            {
                drmp3_uint64 raw = drmp3_get_pcm_frame_count(&m->mp3);
                if (raw > (uint64_t)dec->trim_delay + (uint64_t)dec->trim_padding) {
                    m->total_limit = raw - dec->trim_delay - dec->trim_padding;
                    dec->total_frames = m->total_limit;
                }
            }
            dec->impl = m;
            return TC_OK;
        }
    }

    tc_decoder_close(dec);
    return TC_ERR_UNSUPPORTED;
}

void tc_decoder_close(tc_decoder *dec) {
    if (dec == NULL) return;
    if (dec->impl != NULL) {
        switch (dec->format) {
        case TC_FMT_WAV:
            drwav_uninit(&((dec_wav *)dec->impl)->wav);
            break;
        case TC_FMT_FLAC:
            drflac_close(((dec_flac *)dec->impl)->flac);
            break;
        case TC_FMT_MP3:
            drmp3_uninit(&((dec_mp3 *)dec->impl)->mp3);
            break;
        case TC_FMT_VORBIS: {
            dec_vorbis *v = (dec_vorbis *)dec->impl;
            ov_clear(&v->vf);
            free(v->scratch);
            break;
        }
        case TC_FMT_OPUS:
            op_free(((dec_opus *)dec->impl)->of);
            break;
        default:
            break;
        }
        free(dec->impl);
    }
    if (dec->owns_mmap) {
        tc_mmap_close(&dec->map);
    }
    free(dec->file_buf);
    memset(dec, 0, sizeof(*dec));
}

size_t tc_decoder_read_f32(tc_decoder *dec, float *out, size_t max_frames) {
    size_t got = 0;
    if (dec == NULL || dec->impl == NULL || out == NULL || max_frames == 0) {
        return 0;
    }

    switch (dec->format) {
    case TC_FMT_WAV:
        got = (size_t)drwav_read_pcm_frames_f32(
            &((dec_wav *)dec->impl)->wav, max_frames, out);
        break;
    case TC_FMT_FLAC:
        got = (size_t)drflac_read_pcm_frames_f32(
            ((dec_flac *)dec->impl)->flac, max_frames, out);
        break;
    case TC_FMT_MP3: {
        dec_mp3 *m = (dec_mp3 *)dec->impl;
        /* Discard leading encoder/decoder delay samples. */
        while (m->delay_remaining > 0) {
            float trash[256 * 8];
            size_t chunk = (m->delay_remaining < 256u) ? m->delay_remaining : 256u;
            drmp3_uint64 n = drmp3_read_pcm_frames_f32(&m->mp3, chunk, trash);
            if (n == 0) return 0;
            m->delay_remaining -= (uint32_t)n;
        }
        if (m->total_limit > 0 && dec->cursor_frame >= m->total_limit) {
            return 0;
        }
        if (m->total_limit > 0 && max_frames > m->total_limit - dec->cursor_frame) {
            max_frames = (size_t)(m->total_limit - dec->cursor_frame);
        }
        got = (size_t)drmp3_read_pcm_frames_f32(&m->mp3, max_frames, out);
        break;
    }
    case TC_FMT_VORBIS: {
        dec_vorbis *v = (dec_vorbis *)dec->impl;
        while (got < max_frames) {
            if (v->scratch_pos < v->scratch_frames) {
                size_t avail = v->scratch_frames - v->scratch_pos;
                size_t take = (max_frames - got < avail) ? (max_frames - got) : avail;
                memcpy(out + got * dec->channels,
                       v->scratch + v->scratch_pos * dec->channels,
                       take * dec->channels * sizeof(float));
                v->scratch_pos += take;
                got += take;
            } else {
                float **pcm = NULL;
                long n = ov_read_float(&v->vf, &pcm, 1024, &v->bitstream);
                if (n < 0) continue;
                if (n == 0) break;
                {
                    vorbis_info *info = ov_info(&v->vf, v->bitstream);
                    if (info == NULL || info->channels != (int)dec->channels ||
                        info->rate != (long)dec->sample_rate) break;
                }
                if ((size_t)n > v->scratch_frames) {
                    float *next = (float *)realloc(
                        v->scratch, (size_t)n * dec->channels * sizeof(float));
                    if (next == NULL) break;
                    v->scratch = next;
                }
                {
                    long s;
                    uint32_t c;
                    for (s = 0; s < n; s++) {
                        for (c = 0; c < dec->channels; c++) {
                            v->scratch[(size_t)s * dec->channels + c] = pcm[c][s];
                        }
                    }
                }
                v->scratch_frames = (size_t)n;
                v->scratch_pos = 0;
            }
        }
        break;
    }
    case TC_FMT_OPUS: {
        dec_opus *o = (dec_opus *)dec->impl;
        int n = op_read_float(o->of, out, (int)(max_frames * dec->channels), NULL);
        if (n > 0) got = (size_t)n;
        break;
    }
    default:
        break;
    }

    dec->cursor_frame += got;
    return got;
}

tc_status tc_decoder_seek_frame(tc_decoder *dec, uint64_t frame) {
    if (dec == NULL || dec->impl == NULL) return TC_ERR_INVALID;
    switch (dec->format) {
    case TC_FMT_WAV:
        if (!drwav_seek_to_pcm_frame(&((dec_wav *)dec->impl)->wav, frame)) {
            return TC_ERR_IO;
        }
        break;
    case TC_FMT_FLAC:
        if (!drflac_seek_to_pcm_frame(((dec_flac *)dec->impl)->flac, frame)) {
            return TC_ERR_IO;
        }
        break;
    case TC_FMT_MP3: {
        dec_mp3 *m = (dec_mp3 *)dec->impl;
        if (!drmp3_seek_to_pcm_frame(&m->mp3, frame + dec->trim_delay)) {
            return TC_ERR_IO;
        }
        m->delay_remaining = 0;
        break;
    }
    case TC_FMT_VORBIS: {
        dec_vorbis *v = (dec_vorbis *)dec->impl;
        if (ov_pcm_seek(&v->vf, (ogg_int64_t)frame) != 0) return TC_ERR_IO;
        v->scratch_pos = 0;
        v->scratch_frames = 0;
        break;
    }
    case TC_FMT_OPUS:
        if (op_pcm_seek(((dec_opus *)dec->impl)->of, (ogg_int64_t)frame) != 0) {
            return TC_ERR_IO;
        }
        break;
    default:
        return TC_ERR_UNSUPPORTED;
    }
    dec->cursor_frame = frame;
    return TC_OK;
}
