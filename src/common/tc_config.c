/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "platform/tc_platform.h"
#include "common/tc_config.h"

#include <ctype.h>
#include <errno.h>
#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *trim(char *s) {
    size_t len;
    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
    len = strlen(s);
    while (len > 0 && (s[len - 1] == ' ' || s[len - 1] == '\t' ||
                       s[len - 1] == '\r' || s[len - 1] == '\n')) {
        s[--len] = '\0';
    }
    return s;
}

static void strip_comment(char *s) {
    char *p;
    for (p = s; *p != '\0'; p++) {
        if (*p == '#' || *p == ';') {
            *p = '\0';
            break;
        }
    }
}

void tc_config_defaults(tc_config *cfg) {
    if (cfg == NULL) return;
    memset(cfg, 0, sizeof(*cfg));
    cfg->output_rate = 48000u;
    cfg->ring_ms = 1000u;
    cfg->rg_mode = 0; /* track */
    cfg->preamp_db = 0.0f;
    cfg->clip_prevent = 1;
    cfg->default_shuffle = 3; /* smart */
    cfg->focus = 2.0f;
    cfg->tray = 1;
}

static void warn_line(tc_config_warn_cb cb, void *ud, const char *file,
                      uint32_t line_no, const char *reason, uint32_t *count) {
    if (count != NULL) (*count)++;
    if (cb != NULL) cb(file, line_no, reason, ud);
}

static int parse_int_val(const char *s, int *out) {
    char *end = NULL;
    long v;
    errno = 0;
    v = strtol(s, &end, 10);
    if (errno == ERANGE || end == s || *end != '\0' || v < INT_MIN || v > INT_MAX) return 0;
    *out = (int)v;
    return 1;
}

static int parse_float_val(const char *s, float *out) {
    char *end = NULL;
    double v;
    errno = 0;
    v = strtod(s, &end);
    if (errno == ERANGE || end == s || *end != '\0' ||
        !isfinite(v) || v < -FLT_MAX || v > FLT_MAX) return 0;
    *out = (float)v;
    return 1;
}

tc_status tc_config_read_moth(tc_config *cfg, FILE *fp, const char *path,
                               tc_config_warn_cb warn_cb, void *userdata,
                               uint32_t *out_warnings) {
    char line[512];
    char section[64] = "";
    uint32_t line_no = 0;
    uint32_t warnings = 0;

    if (out_warnings != NULL) *out_warnings = 0;
    if (cfg == NULL || fp == NULL || path == NULL) return TC_ERR_INVALID;

    while (fgets(line, sizeof(line), fp) != NULL) {
        char *p, *eq, *k, *v;
        line_no++;
        strip_comment(line);
        p = trim(line);
        if (p[0] == '\0') continue;

        if (p[0] == '[') {
            char *close = strchr(p, ']');
            if (close == NULL || close[1] != '\0') {
                warn_line(warn_cb, userdata, path, line_no,
                          "malformed section header", &warnings);
                continue;
            }
            *close = '\0';
            snprintf(section, sizeof(section), "%s", trim(p + 1));
            continue;
        }

        eq = strchr(p, '=');
        if (eq == NULL) {
            warn_line(warn_cb, userdata, path, line_no,
                      "missing '=' in key/value", &warnings);
            continue;
        }
        *eq = '\0';
        k = trim(p);
        v = trim(eq + 1);
        if (k[0] == '\0' || v[0] == '\0') {
            warn_line(warn_cb, userdata, path, line_no,
                      "empty key or value", &warnings);
            continue;
        }

        if (strcmp(section, "audio") == 0) {
            int iv = 0;
            float fv = 0.0f;
            if (strcmp(k, "output_rate") == 0) {
                if (parse_int_val(v, &iv) && iv >= 8000 && iv <= 384000) {
                    cfg->output_rate = (uint32_t)iv;
                } else {
                    warn_line(warn_cb, userdata, path, line_no, "invalid output_rate", &warnings);
                }
            } else if (strcmp(k, "ring_ms") == 0) {
                if (parse_int_val(v, &iv) && iv >= 50 && iv <= 10000) {
                    cfg->ring_ms = (uint32_t)iv;
                } else {
                    warn_line(warn_cb, userdata, path, line_no, "invalid ring_ms", &warnings);
                }
            } else if (strcmp(k, "replaygain") == 0) {
                if (strcmp(v, "track") == 0) cfg->rg_mode = 0;
                else if (strcmp(v, "album") == 0) cfg->rg_mode = 1;
                else if (strcmp(v, "off") == 0) cfg->rg_mode = 2;
                else warn_line(warn_cb, userdata, path, line_no, "invalid replaygain mode", &warnings);
            } else if (strcmp(k, "preamp_db") == 0) {
                if (parse_float_val(v, &fv) && fv >= -24.0f && fv <= 24.0f) {
                    cfg->preamp_db = fv;
                } else {
                    warn_line(warn_cb, userdata, path, line_no, "invalid preamp_db", &warnings);
                }
            } else if (strcmp(k, "clip_prevent") == 0) {
                if (parse_int_val(v, &iv) && (iv == 0 || iv == 1)) {
                    cfg->clip_prevent = iv;
                } else {
                    warn_line(warn_cb, userdata, path, line_no, "invalid clip_prevent", &warnings);
                }
            }
        } else if (strcmp(section, "daemon") == 0) {
            int iv = 0;
            int *flag = strcmp(k, "tray") == 0 ? &cfg->tray :
                        strcmp(k, "stop_with_player") == 0 ? &cfg->stop_with_player :
                        NULL;
            if (flag != NULL) {
                if (parse_int_val(v, &iv) && (iv == 0 || iv == 1)) *flag = iv;
                else warn_line(warn_cb, userdata, path, line_no,
                               "expected 0 or 1", &warnings);
            }
        } else if (strcmp(section, "shuffle") == 0) {
            float fv = 0.0f;
            if (strcmp(k, "default_mode") == 0) {
                if (strcmp(v, "off") == 0) cfg->default_shuffle = 0;
                else if (strcmp(v, "album") == 0) cfg->default_shuffle = 1;
                else if (strcmp(v, "plain") == 0) cfg->default_shuffle = 2;
                else if (strcmp(v, "smart") == 0) cfg->default_shuffle = 3;
                else warn_line(warn_cb, userdata, path, line_no, "invalid default_mode", &warnings);
            } else if (strcmp(k, "focus") == 0) {
                if (parse_float_val(v, &fv) && fv >= 0.5f && fv <= 5.0f) {
                    cfg->focus = fv;
                } else {
                    warn_line(warn_cb, userdata, path, line_no, "invalid focus", &warnings);
                }
            }
        }
    }

    if (out_warnings != NULL) *out_warnings = warnings;
    return TC_OK;
}

tc_status tc_config_load_moth(tc_config *cfg, const char *path,
                               tc_config_warn_cb warn_cb, void *userdata,
                               uint32_t *out_warnings) {
    FILE *fp;
    tc_status result;
    if (out_warnings != NULL) *out_warnings = 0;
    if (cfg == NULL || path == NULL) return TC_ERR_INVALID;
    fp = tc_file_open(path, "r");
    if (fp == NULL) return TC_OK;
    result = tc_config_read_moth(cfg, fp, path, warn_cb, userdata, out_warnings);
    fclose(fp);
    return result;
}

tc_status tc_config_read_moods(tc_config *cfg, FILE *fp, const char *path,
                               tc_config_warn_cb warn_cb, void *userdata,
                               uint32_t *out_warnings) {
    char line[512];
    char section[64] = "";
    uint32_t line_no = 0;
    uint32_t warnings = 0;

    if (out_warnings != NULL) *out_warnings = 0;
    if (cfg == NULL || fp == NULL || path == NULL) return TC_ERR_INVALID;

    while (fgets(line, sizeof(line), fp) != NULL) {
        char *p, *eq, *k, *v, *comma;
        line_no++;
        strip_comment(line);
        p = trim(line);
        if (p[0] == '\0') continue;

        if (p[0] == '[') {
            char *close = strchr(p, ']');
            if (close == NULL || close[1] != '\0') {
                warn_line(warn_cb, userdata, path, line_no,
                          "malformed section header", &warnings);
                continue;
            }
            *close = '\0';
            snprintf(section, sizeof(section), "%s", trim(p + 1));
            continue;
        }

        eq = strchr(p, '=');
        if (eq == NULL) {
            warn_line(warn_cb, userdata, path, line_no,
                      "missing '=' in key/value", &warnings);
            continue;
        }
        *eq = '\0';
        k = trim(p);
        v = trim(eq + 1);
        if (strcmp(section, "points") == 0) {
            float e = 0.0f, b = 0.0f;
            comma = strchr(v, ',');
            if (comma == NULL) {
                warn_line(warn_cb, userdata, path, line_no,
                          "expected energy, brightness", &warnings);
                continue;
            }
            *comma = '\0';
            if (!parse_float_val(trim(v), &e) || !parse_float_val(trim(comma + 1), &b) ||
                e < -1.0f || e > 1.0f || b < -1.0f || b > 1.0f) {
                warn_line(warn_cb, userdata, path, line_no,
                          "mood coords must be in [-1, 1]", &warnings);
                continue;
            }
            if (cfg->mood_point_count < TC_MOOD_POINTS_MAX) {
                tc_mood_point *mp = &cfg->mood_points[cfg->mood_point_count++];
                snprintf(mp->name, sizeof(mp->name), "%s", k);
                mp->energy = e;
                mp->brightness = b;
            }
        }
    }

    if (out_warnings != NULL) *out_warnings = warnings;
    return TC_OK;
}

tc_status tc_config_load_moods(tc_config *cfg, const char *path,
                               tc_config_warn_cb warn_cb, void *userdata,
                               uint32_t *out_warnings) {
    FILE *fp;
    tc_status result;
    if (out_warnings != NULL) *out_warnings = 0;
    if (cfg == NULL || path == NULL) return TC_ERR_INVALID;
    fp = tc_file_open(path, "r");
    if (fp == NULL) return TC_OK;
    result = tc_config_read_moods(cfg, fp, path, warn_cb, userdata, out_warnings);
    fclose(fp);
    return result;
}
