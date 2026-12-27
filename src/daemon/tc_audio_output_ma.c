/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "daemon/tc_audio_engine.h"

#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_DECODING
#include "miniaudio.h"

#include <stdlib.h>

struct tc_audio_device {
    ma_device device;
    ma_context *null_ctx;
    tc_audio_engine *engine;
};

static void ma_data_cb(ma_device *dev, void *output, const void *input,
                       ma_uint32 frame_count) {
    tc_audio_engine *e = (tc_audio_engine *)dev->pUserData;
    (void)input;
    tc_engine_render_callback(e, (float *)output, (size_t)frame_count);
}

tc_status tc_audio_device_start(tc_audio_engine *e, tc_audio_device **out_dev) {
    tc_audio_device *d;
    ma_device_config cfg;

    if (e == NULL || out_dev == NULL) return TC_ERR_INVALID;
    *out_dev = NULL;

    d = (tc_audio_device *)calloc(1, sizeof(*d));
    if (d == NULL) return TC_ERR_NO_MEMORY;
    d->engine = e;

    cfg = ma_device_config_init(ma_device_type_playback);
    cfg.playback.format = ma_format_f32;
    cfg.playback.channels = e->out_channels;
    cfg.sampleRate = e->out_rate;
    cfg.dataCallback = ma_data_cb;
    cfg.pUserData = e;

    if (ma_device_init(NULL, &cfg, &d->device) != MA_SUCCESS) {
        free(d);
        return TC_ERR_IO;
    }
    if (ma_device_start(&d->device) != MA_SUCCESS) {
        ma_device_uninit(&d->device);
        free(d);
        return TC_ERR_IO;
    }
    *out_dev = d;
    return TC_OK;
}

tc_status tc_audio_device_start_null(tc_audio_engine *e, tc_audio_device **out_dev) {
    tc_audio_device *d;
    ma_context *ctx;
    ma_backend backends[1] = { ma_backend_null };
    ma_device_config cfg;

    if (e == NULL || out_dev == NULL) return TC_ERR_INVALID;
    *out_dev = NULL;

    d = (tc_audio_device *)calloc(1, sizeof(*d));
    if (d == NULL) return TC_ERR_NO_MEMORY;
    d->engine = e;

    ctx = (ma_context *)calloc(1, sizeof(*ctx));
    if (ctx == NULL) {
        free(d);
        return TC_ERR_NO_MEMORY;
    }
    if (ma_context_init(backends, 1, NULL, ctx) != MA_SUCCESS) {
        free(ctx);
        free(d);
        return TC_ERR_IO;
    }

    cfg = ma_device_config_init(ma_device_type_playback);
    cfg.playback.format = ma_format_f32;
    cfg.playback.channels = e->out_channels;
    cfg.sampleRate = e->out_rate;
    cfg.dataCallback = ma_data_cb;
    cfg.pUserData = e;

    if (ma_device_init(ctx, &cfg, &d->device) != MA_SUCCESS) {
        ma_context_uninit(ctx);
        free(ctx);
        free(d);
        return TC_ERR_IO;
    }
    if (ma_device_start(&d->device) != MA_SUCCESS) {
        ma_device_uninit(&d->device);
        ma_context_uninit(ctx);
        free(ctx);
        free(d);
        return TC_ERR_IO;
    }
    *out_dev = d;
    d->null_ctx = ctx;
    return TC_OK;
}

void tc_audio_device_stop(tc_audio_device *dev) {
    if (dev == NULL) return;
    ma_device_uninit(&dev->device);
    if (dev->null_ctx != NULL) {
        ma_context_uninit(dev->null_ctx);
        free(dev->null_ctx);
    }
    free(dev);
}
