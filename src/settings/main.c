/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "common/tc_version.h"
#include "settings/tc_ini_edit.h"

#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    if (argc <= 1) {
        puts(TC_SETTINGS_NAME " " TC_VERSION);
        return 0;
    }
    if (strcmp(argv[1], "--version") == 0) {
        puts(TC_SETTINGS_NAME " " TC_VERSION);
        return 0;
    }
    if (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0) {
        puts("Usage: " TC_SETTINGS_NAME " [--get <file> <sec> <key> | --set <file> <sec> <key> <val> | --version | --help]");
        puts(TC_APP_NAME " optional settings editor.");
        return 0;
    }
    if (strcmp(argv[1], "--get") == 0 && argc == 5) {
        tc_ini_doc doc;
        char val[256];
        tc_ini_init(&doc);
        if (tc_ini_load(&doc, argv[2]) != TC_OK ||
            tc_ini_get(&doc, argv[3], argv[4], val, sizeof(val)) != TC_OK) {
            tc_ini_free(&doc);
            fprintf(stderr, "%s: key not found\n", TC_SETTINGS_NAME);
            return 1;
        }
        puts(val);
        tc_ini_free(&doc);
        return 0;
    }
    if (strcmp(argv[1], "--set") == 0 && argc == 6) {
        tc_ini_doc doc;
        char err[128] = "";
        tc_status st;
        tc_ini_init(&doc);
        if (tc_ini_load(&doc, argv[2]) != TC_OK) {
            tc_ini_free(&doc);
            fprintf(stderr, "%s: cannot read configuration\n", TC_SETTINGS_NAME);
            return 1;
        }
        st = tc_ini_set(&doc, argv[2], argv[3], argv[4], argv[5], err, sizeof(err));
        if (st != TC_OK) {
            tc_ini_free(&doc);
            fprintf(stderr, "%s: %s\n", TC_SETTINGS_NAME, err);
            return 1;
        }
        st = tc_ini_save_atomic(&doc, argv[2]);
        tc_ini_free(&doc);
        if (st != TC_OK) {
            fprintf(stderr, "%s: save failed: %s\n", TC_SETTINGS_NAME, tc_status_str(st));
            return 1;
        }
        return 0;
    }
    fprintf(stderr, "%s: unknown option: %s\n", TC_SETTINGS_NAME, argv[1]);
    return 1;
}
