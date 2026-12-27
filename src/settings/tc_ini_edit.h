/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#ifndef TC_INI_EDIT_H
#define TC_INI_EDIT_H

/*
 * Comment- and unknown-key-preserving INI editor for thoughtcrime-settings.
 * Manages moart.conf, recdep.conf, and moods.conf.
 *
 * - Load + save without edits is byte-for-byte identical.
 * - Preserves comments, blank lines, ordering, and unknown keys.
 * - Validates known keys and refuses bad values with an explicit reason.
 * - Saves atomically via tc_file_replace_atomic.
 * - Never writes runtime player state (volume, shuffle, repeat).
 */

#include "platform/tc_platform.h"

#include <stddef.h>
#include <stdint.h>

typedef struct tc_ini_line {
    char *raw;       /* exact line text including trailing newline if present */
    char section[64];
    char key[64];
    int is_kv;
} tc_ini_line;

typedef struct tc_ini_doc {
    tc_ini_line *lines;
    size_t count;
    size_t cap;
    char path[1024];
} tc_ini_doc;

void tc_ini_init(tc_ini_doc *doc);
void tc_ini_free(tc_ini_doc *doc);

tc_status tc_ini_load(tc_ini_doc *doc, const char *path);
tc_status tc_ini_save_atomic(const tc_ini_doc *doc, const char *path);

/* Returns 1 if valid, 0 if invalid (writing reason into err_buf). */
int tc_ini_validate(const char *filename, const char *section,
                    const char *key, const char *value,
                    char *err_buf, size_t err_cap);

/* Sets section/key=value after validation. Appends if absent. */
tc_status tc_ini_set(tc_ini_doc *doc, const char *filename,
                     const char *section, const char *key,
                     const char *value, char *err_buf, size_t err_cap);

/* Gets value for section/key into out (returns TC_ERR_NOT_FOUND if absent). */
tc_status tc_ini_get(const tc_ini_doc *doc, const char *section,
                     const char *key, char *out, size_t out_cap);

#endif /* TC_INI_EDIT_H */
