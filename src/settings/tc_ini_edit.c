/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "platform/tc_platform.h"
#include "settings/tc_ini_edit.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *dup_str(const char *s) {
    size_t len = strlen(s);
    char *copy = (char *)malloc(len + 1u);
    if (copy == NULL) return NULL;
    memcpy(copy, s, len + 1u);
    return copy;
}

static char *trim_inplace(char *s) {
    size_t len;
    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
    len = strlen(s);
    while (len > 0 && (s[len - 1] == ' ' || s[len - 1] == '\t' ||
                       s[len - 1] == '\r' || s[len - 1] == '\n')) {
        s[--len] = '\0';
    }
    return s;
}

static int parse_int_strict(const char *s, long *out) {
    char *end = NULL;
    long v;
    if (s == NULL || s[0] == '\0') return 0;
    v = strtol(s, &end, 10);
    if (end == s || *end != '\0') return 0;
    *out = v;
    return 1;
}

static int parse_float_strict(const char *s, double *out) {
    char *end = NULL;
    double v;
    if (s == NULL || s[0] == '\0') return 0;
    v = strtod(s, &end);
    if (end == s || *end != '\0') return 0;
    *out = v;
    return 1;
}

static tc_status push_line(tc_ini_doc *doc, const char *raw,
                           const char *section, const char *key, int is_kv) {
    tc_ini_line *ln;
    if (doc->count == doc->cap) {
        size_t new_cap = (doc->cap == 0) ? 16u : doc->cap * 2u;
        tc_ini_line *next = (tc_ini_line *)realloc(
            doc->lines, new_cap * sizeof(tc_ini_line));
        if (next == NULL) return TC_ERR_NO_MEMORY;
        doc->lines = next;
        doc->cap = new_cap;
    }
    ln = &doc->lines[doc->count];
    memset(ln, 0, sizeof(*ln));
    ln->raw = dup_str(raw);
    if (ln->raw == NULL) return TC_ERR_NO_MEMORY;
    if (section != NULL) snprintf(ln->section, sizeof(ln->section), "%s", section);
    if (key != NULL) snprintf(ln->key, sizeof(ln->key), "%s", key);
    ln->is_kv = is_kv;
    doc->count++;
    return TC_OK;
}

void tc_ini_init(tc_ini_doc *doc) {
    if (doc == NULL) return;
    memset(doc, 0, sizeof(*doc));
}

void tc_ini_free(tc_ini_doc *doc) {
    size_t i;
    if (doc == NULL) return;
    for (i = 0; i < doc->count; i++) free(doc->lines[i].raw);
    free(doc->lines);
    memset(doc, 0, sizeof(*doc));
}

tc_status tc_ini_load(tc_ini_doc *doc, const char *path) {
    FILE *fp;
    char buf[1024];
    char cur_sec[64] = "";

    if (doc == NULL || path == NULL) return TC_ERR_INVALID;
    tc_ini_free(doc);
    snprintf(doc->path, sizeof(doc->path), "%s", path);

    fp = tc_file_open(path, "rb");
    if (fp == NULL) {
        int exists = tc_path_exists(path);
        return exists == 0 ? TC_OK : TC_ERR_IO;
    }

    while (fgets(buf, sizeof(buf), fp) != NULL) {
        char copy[1024];
        char *p, *eq;
        snprintf(copy, sizeof(copy), "%s", buf);
        /* Strip trailing comments only for key parsing; raw is untouched. */
        p = copy;
        while (*p != '\0') {
            if (*p == '#' || *p == ';') { *p = '\0'; break; }
            p++;
        }
        p = trim_inplace(copy);
        if (p[0] == '[') {
            char *close = strchr(p, ']');
            if (close != NULL && close[1] == '\0') {
                *close = '\0';
                snprintf(cur_sec, sizeof(cur_sec), "%s", trim_inplace(p + 1));
            }
            if (push_line(doc, buf, cur_sec, "", 0) != TC_OK) {
                fclose(fp);
                return TC_ERR_NO_MEMORY;
            }
            continue;
        }
        eq = strchr(p, '=');
        if (eq != NULL) {
            char *k;
            *eq = '\0';
            k = trim_inplace(p);
            if (k[0] != '\0') {
                if (push_line(doc, buf, cur_sec, k, 1) != TC_OK) {
                    fclose(fp);
                    return TC_ERR_NO_MEMORY;
                }
                continue;
            }
        }
        if (push_line(doc, buf, cur_sec, "", 0) != TC_OK) {
            fclose(fp);
            return TC_ERR_NO_MEMORY;
        }
    }
    if (ferror(fp)) {
        fclose(fp);
        return TC_ERR_IO;
    }
    fclose(fp);
    return TC_OK;
}

tc_status tc_ini_save_atomic(const tc_ini_doc *doc, const char *path) {
    char tmp[1280];
    FILE *fp;
    size_t i;

    if (doc == NULL || path == NULL || path[0] == '\0') return TC_ERR_INVALID;
    if (snprintf(tmp, sizeof(tmp), "%s.tmp", path) >= (int)sizeof(tmp)) {
        return TC_ERR_OVERFLOW;
    }
    fp = tc_file_open(tmp, "wb");
    if (fp == NULL) return TC_ERR_IO;
    for (i = 0; i < doc->count; i++) {
        size_t len = strlen(doc->lines[i].raw);
        if (len > 0 && fwrite(doc->lines[i].raw, 1, len, fp) != len) {
            fclose(fp);
            (void)tc_file_remove(tmp);
            return TC_ERR_IO;
        }
    }
    {
        int flush_error = fflush(fp);
        int close_error = fclose(fp);
        if (flush_error != 0 || close_error != 0) {
            (void)tc_file_remove(tmp);
            return TC_ERR_IO;
        }
    }
    return tc_file_replace_atomic(tmp, path);
}

static void set_reason(char *buf, size_t cap, const char *msg) {
    if (buf != NULL && cap > 0) snprintf(buf, cap, "%s", msg);
}

int tc_ini_validate(const char *filename, const char *section,
                    const char *key, const char *value,
                    char *err_buf, size_t err_cap) {
    long iv = 0;
    double dv = 0.0;

    if (section == NULL || key == NULL || value == NULL ||
        key[0] == '\0' || value[0] == '\0') {
        set_reason(err_buf, err_cap, "section, key, and value must be non-empty");
        return 0;
    }

    /* Volume, shuffle, and repeat belong in player state, not config files. */
    if (strcmp(key, "volume") == 0 || strcmp(key, "shuffle") == 0 ||
        strcmp(key, "repeat") == 0) {
        set_reason(err_buf, err_cap, "volume, shuffle, and repeat stay in player state");
        return 0;
    }

    if (filename != NULL && (strstr(filename, "moth.conf") != NULL || strstr(filename, "moart.conf") != NULL)) {
        if (strcmp(section, "daemon") == 0 &&
            (strcmp(key, "tray") == 0 || strcmp(key, "stop_with_player") == 0)) {
            if (!parse_int_strict(value, &iv) || (iv != 0 && iv != 1)) {
                set_reason(err_buf, err_cap, "tray and stop_with_player must be 0 or 1");
                return 0;
            }
        } else if (strcmp(section, "audio") == 0) {
            if (strcmp(key, "output_rate") == 0) {
                if (!parse_int_strict(value, &iv) || iv < 8000 || iv > 384000) {
                    set_reason(err_buf, err_cap, "output_rate must be integer 8000..384000");
                    return 0;
                }
            } else if (strcmp(key, "ring_ms") == 0) {
                if (!parse_int_strict(value, &iv) || iv < 50 || iv > 10000) {
                    set_reason(err_buf, err_cap, "ring_ms must be integer 50..10000");
                    return 0;
                }
            } else if (strcmp(key, "replaygain") == 0) {
                if (strcmp(value, "track") != 0 &&
                    strcmp(value, "album") != 0 &&
                    strcmp(value, "off") != 0) {
                    set_reason(err_buf, err_cap, "replaygain must be track|album|off");
                    return 0;
                }
            } else if (strcmp(key, "preamp_db") == 0) {
                if (!parse_float_strict(value, &dv) || dv < -24.0 || dv > 24.0) {
                    set_reason(err_buf, err_cap, "preamp_db must be -24.0..24.0");
                    return 0;
                }
            } else if (strcmp(key, "clip_prevent") == 0) {
                if (!parse_int_strict(value, &iv) || (iv != 0 && iv != 1)) {
                    set_reason(err_buf, err_cap, "clip_prevent must be 0 or 1");
                    return 0;
                }
            }
        } else if (strcmp(section, "shuffle") == 0) {
            if (strcmp(key, "default_mode") == 0) {
                if (strcmp(value, "off") != 0 && strcmp(value, "album") != 0 &&
                    strcmp(value, "plain") != 0 && strcmp(value, "smart") != 0) {
                    set_reason(err_buf, err_cap, "default_mode must be off|album|plain|smart");
                    return 0;
                }
            } else if (strcmp(key, "focus") == 0) {
                if (!parse_float_strict(value, &dv) || dv < 0.5 || dv > 5.0) {
                    set_reason(err_buf, err_cap, "focus must be 0.5..5.0");
                    return 0;
                }
            }
        }
    } else if (filename != NULL && strstr(filename, "moods.conf") != NULL &&
               strcmp(section, "points") == 0) {
        char copy[128];
        char *comma;
        double e = 0.0, b = 0.0;
        snprintf(copy, sizeof(copy), "%s", value);
        comma = strchr(copy, ',');
        if (comma == NULL) {
            set_reason(err_buf, err_cap, "mood point must be 'energy, brightness'");
            return 0;
        }
        *comma = '\0';
        if (!parse_float_strict(trim_inplace(copy), &e) ||
            !parse_float_strict(trim_inplace(comma + 1), &b) ||
            e < -1.0 || e > 1.0 || b < -1.0 || b > 1.0) {
            set_reason(err_buf, err_cap, "mood coords must be in -1.0..1.0");
            return 0;
        }
    }
    return 1;
}

tc_status tc_ini_set(tc_ini_doc *doc, const char *filename,
                     const char *section, const char *key,
                     const char *value, char *err_buf, size_t err_cap) {
    char new_line[512];
    size_t i;

    if (doc == NULL) return TC_ERR_INVALID;
    if (!tc_ini_validate(filename, section, key, value, err_buf, err_cap)) {
        return TC_ERR_INVALID;
    }
    snprintf(new_line, sizeof(new_line), "%s = %s\n", key, value);

    for (i = 0; i < doc->count; i++) {
        tc_ini_line *ln = &doc->lines[i];
        if (ln->is_kv && strcmp(ln->section, section) == 0 &&
            strcmp(ln->key, key) == 0) {
            char *next = dup_str(new_line);
            if (next == NULL) return TC_ERR_NO_MEMORY;
            free(ln->raw);
            ln->raw = next;
            return TC_OK;
        }
    }

    /* Section not found or key missing: append section header + key line. */
    {
        int sec_found = 0;
        for (i = 0; i < doc->count; i++) {
            if (strcmp(doc->lines[i].section, section) == 0) {
                sec_found = 1;
                break;
            }
        }
        if (!sec_found) {
            char hdr[128];
            snprintf(hdr, sizeof(hdr), "\n[%s]\n", section);
            if (push_line(doc, hdr, section, "", 0) != TC_OK) {
                return TC_ERR_NO_MEMORY;
            }
        }
        return push_line(doc, new_line, section, key, 1);
    }
}

tc_status tc_ini_get(const tc_ini_doc *doc, const char *section,
                     const char *key, char *out, size_t out_cap) {
    size_t i;
    if (doc == NULL || section == NULL || key == NULL ||
        out == NULL || out_cap == 0) {
        return TC_ERR_INVALID;
    }
    for (i = 0; i < doc->count; i++) {
        const tc_ini_line *ln = &doc->lines[i];
        if (ln->is_kv && strcmp(ln->section, section) == 0 &&
            strcmp(ln->key, key) == 0) {
            char copy[1024];
            char *eq, *comment;
            snprintf(copy, sizeof(copy), "%s", ln->raw);
            comment = copy;
            while (*comment != '\0') {
                if (*comment == '#' || *comment == ';') { *comment = '\0'; break; }
                comment++;
            }
            eq = strchr(copy, '=');
            if (eq == NULL) continue;
            snprintf(out, out_cap, "%s", trim_inplace(eq + 1));
            return TC_OK;
        }
    }
    return TC_ERR_NOT_FOUND;
}
