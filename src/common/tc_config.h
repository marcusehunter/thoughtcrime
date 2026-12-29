/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#ifndef TC_CONFIG_H
#define TC_CONFIG_H

/*
 * INI configuration parser for moth.conf and moods.conf.
 * Works when files are absent (uses defaults). Reports bad lines via callback
 * without failing startup. Pure ISO C11, bounded buffers.
 */

#include "platform/tc_platform.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define TC_MOOD_POINTS_MAX 32

typedef struct tc_mood_point {
    char name[64];
    float energy;
    float brightness;
} tc_mood_point;

typedef struct tc_config {
    uint32_t output_rate;
    uint32_t ring_ms;
    int rg_mode;         /* 0=track, 1=album, 2=off */
    float preamp_db;
    int clip_prevent;
    int default_shuffle; /* 0=off, 1=album, 2=plain, 3=smart */
    float focus;
    int tray;             /* show the tray icon */
    int stop_with_player; /* quit when the last player window closes */

    tc_mood_point mood_points[TC_MOOD_POINTS_MAX];
    uint32_t mood_point_count;
} tc_config;

typedef void (*tc_config_warn_cb)(const char *file, uint32_t line_no,
                                  const char *reason, void *userdata);

void tc_config_defaults(tc_config *cfg);

/* Loads moth.conf (returns TC_OK if file absent). Counts bad lines in *out_warnings. */
/* Read from a caller-owned stream without closing it. */
tc_status tc_config_read_moth(tc_config *cfg, FILE *fp, const char *path,
                             tc_config_warn_cb warn_cb, void *userdata,
                             uint32_t *out_warnings);
tc_status tc_config_read_moods(tc_config *cfg, FILE *fp, const char *path,
                              tc_config_warn_cb warn_cb, void *userdata,
                              uint32_t *out_warnings);

tc_status tc_config_load_moth(tc_config *cfg, const char *path,
                               tc_config_warn_cb warn_cb, void *userdata,
                               uint32_t *out_warnings);

/* Loads moods.conf (returns TC_OK if file absent). Counts bad lines in *out_warnings. */
tc_status tc_config_load_moods(tc_config *cfg, const char *path,
                               tc_config_warn_cb warn_cb, void *userdata,
                               uint32_t *out_warnings);

#endif /* TC_CONFIG_H */
