/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "platform/tc_platform.h"
#include "settings/tc_ini_edit.h"

#include <stdio.h>
#include <string.h>

#define CHECK(cond, msg)                                                 \
    do {                                                                 \
        if (!(cond)) {                                                   \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, msg);\
            failures++;                                                  \
        }                                                                \
    } while (0)

static int read_file_all(const char *path, char *buf, size_t cap) {
    FILE *fp = fopen(path, "rb");
    size_t n;
    if (fp == NULL) return -1;
    n = fread(buf, 1, cap - 1u, fp);
    fclose(fp);
    buf[n] = '\0';
    return (int)n;
}

int test_settings_all(void) {
    int failures = 0;
    tc_ini_doc doc;
    const char *orig =
        "# top comment\n"
        "[audio]\n"
        "output_rate = 48000\n"
        "unknown_key = keep_me\n"
        "\n"
        "# shuffle notes\n"
        "[shuffle]\n"
        "focus = 2.0\n";
    char buf1[1024];
    char val[128];
    char err[128];
    FILE *fp;

    CHECK(tc_dir_ensure("./_tc_set_tmp") == TC_OK, "mkdir set tmp");
    fp = fopen("./_tc_set_tmp/moart.conf", "wb");
    CHECK(fp != NULL, "write moart.conf");
    if (fp != NULL) {
        fputs(orig, fp);
        fclose(fp);
    }

    /* 1. Load + save changes nothing byte-for-byte. */
    tc_ini_init(&doc);
    CHECK(tc_ini_load(&doc, "./_tc_set_tmp/moart.conf") == TC_OK, "ini load");
    CHECK(tc_ini_save_atomic(&doc, "./_tc_set_tmp/out.conf") == TC_OK, "ini save");
    CHECK(read_file_all("./_tc_set_tmp/out.conf", buf1, sizeof(buf1)) > 0, "read out.conf");
    CHECK(strcmp(buf1, orig) == 0, "load+save preserves bytes/comments/unknown keys");

    /* 2. Bad values refused with a reason. */
    CHECK(tc_ini_set(&doc, "moart.conf", "audio", "output_rate", "123", err, sizeof(err)) != TC_OK &&
          err[0] != '\0', "bad output_rate refused");
    CHECK(tc_ini_set(&doc, "moart.conf", "audio", "replaygain", "loud", err, sizeof(err)) != TC_OK &&
          err[0] != '\0', "bad replaygain refused");
    CHECK(tc_ini_set(&doc, "moart.conf", "shuffle", "focus", "9.9", err, sizeof(err)) != TC_OK &&
          err[0] != '\0', "bad focus refused");
    CHECK(tc_ini_set(&doc, "moart.conf", "audio", "volume", "50", err, sizeof(err)) != TC_OK &&
          strstr(err, "state") != NULL, "volume refused (stays in player state)");
    CHECK(tc_ini_set(&doc, "moods.conf", "points", "Bad", "2.0, 0.0", err, sizeof(err)) != TC_OK &&
          err[0] != '\0', "bad mood coord refused");

    /* 3. Valid edit keeps comments and unknown_key intact. */
    CHECK(tc_ini_set(&doc, "moart.conf", "audio", "output_rate", "44100", err, sizeof(err)) == TC_OK,
          "valid output_rate accepted");
    CHECK(tc_ini_get(&doc, "audio", "unknown_key", val, sizeof(val)) == TC_OK &&
          strcmp(val, "keep_me") == 0, "unknown key still present");
    CHECK(tc_ini_get(&doc, "audio", "output_rate", val, sizeof(val)) == TC_OK &&
          strcmp(val, "44100") == 0, "output_rate updated");

    tc_ini_free(&doc);
    (void)remove("./_tc_set_tmp/moart.conf");
    (void)remove("./_tc_set_tmp/out.conf");
    (void)remove("./_tc_set_tmp");
    return failures;
}
