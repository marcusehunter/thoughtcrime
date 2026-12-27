/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "platform/tc_platform.h"

#include <stdio.h>
#include <string.h>

#define CHECK(cond, msg)                                                 \
    do {                                                                 \
        if (!(cond)) {                                                   \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, msg);\
            failures++;                                                  \
        }                                                                \
    } while (0)

int test_platform_all(void) {
    int failures = 0;
    int64_t wall = 0;
    uint64_t mono_a = 0;
    uint64_t mono_b = 0;
    char buf[4096];
    char tiny[4];
    tc_mmap map;
    FILE *fp;
    const char *dir = "./_tc_test_tmp/nested";
    const char *src = "./_tc_test_tmp/nested/a.tmp";
    const char *dst = "./_tc_test_tmp/nested/b.dat";
    const char *payload = "thoughtcrime-stage0";

    CHECK(tc_wall_time_sec(NULL) == TC_ERR_INVALID, "wall NULL check");
    CHECK(tc_monotonic_ns(NULL) == TC_ERR_INVALID, "mono NULL check");
    CHECK(tc_wall_time_sec(&wall) == TC_OK && wall > 0, "wall time positive");
    CHECK(tc_monotonic_ns(&mono_a) == TC_OK, "mono_a");
    CHECK(tc_monotonic_ns(&mono_b) == TC_OK && mono_b >= mono_a, "mono non-decreasing");

    CHECK(tc_status_str(TC_OK) != NULL, "status_str TC_OK");
    CHECK(tc_status_str(TC_ERR_UNSUPPORTED) != NULL, "status_str UNSUPPORTED");

    CHECK(tc_config_dir(tiny, sizeof(tiny)) == TC_ERR_OVERFLOW ||
          tc_config_dir(tiny, sizeof(tiny)) == TC_ERR_NOT_FOUND,
          "config_dir small buffer");
    if (tc_config_dir(buf, sizeof(buf)) == TC_OK) {
        CHECK(strstr(buf, "thoughtcrime") != NULL, "config_dir contains app name");
    }

    CHECK(tc_dir_ensure(dir) == TC_OK, "dir_ensure nested");
    CHECK(tc_path_exists(dir) == 1, "path_exists dir");
    CHECK(tc_path_exists("./_tc_test_tmp/does_not_exist") == 0, "path_exists missing");

    fp = fopen(src, "wb");
    CHECK(fp != NULL, "fopen src");
    if (fp != NULL) {
        CHECK(fwrite(payload, 1, strlen(payload), fp) == strlen(payload), "fwrite");
        CHECK(fclose(fp) == 0, "fclose src");
    }
    CHECK(tc_file_replace_atomic(src, dst) == TC_OK, "atomic replace");
    CHECK(tc_path_exists(src) == 0, "src removed after replace");
    CHECK(tc_path_exists(dst) == 1, "dst exists after replace");

    CHECK(tc_mmap_open_ro(dst, &map) == TC_OK, "mmap open ro");
    CHECK(map.size == strlen(payload), "mmap size");
    CHECK(map.data != NULL && memcmp(map.data, payload, map.size) == 0, "mmap content");
    tc_mmap_close(&map);
    CHECK(map.data == NULL && map.size == 0, "mmap closed");

    CHECK(remove(dst) == 0, "cleanup dst");
    CHECK(remove(dir) == 0, "cleanup nested");
    CHECK(remove("./_tc_test_tmp") == 0, "cleanup tmp");

    return failures;
}
