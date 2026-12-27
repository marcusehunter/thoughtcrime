/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "common/tc_version.h"
#include "ui/tc_ui.h"

#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    tc_ui_opts opts;
    int i;

    memset(&opts, 0, sizeof(opts));
    opts.width = 960;
    opts.height = 600;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--version") == 0) {
            puts(TC_TPD_NAME " " TC_VERSION);
            return 0;
        }
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            puts("Usage: " TC_TPD_NAME " [--size WxH] [--library <path>] [--socket <path>] [--screenshot <file.bmp>] [--headless]");
            puts(TC_APP_NAME " Thought Police Department (player window).");
            return 0;
        }
        if (strcmp(argv[i], "--size") == 0 && i + 1 < argc) {
            int w = 0, h = 0;
            if (sscanf(argv[++i], "%dx%d", &w, &h) == 2 && w >= 240 && h >= 135) {
                opts.width = w;
                opts.height = h;
            } else {
                fprintf(stderr, "%s: invalid --size\n", TC_TPD_NAME);
                return 1;
            }
        } else if (strcmp(argv[i], "--library") == 0 && i + 1 < argc) {
            opts.library_path = argv[++i];
        } else if (strcmp(argv[i], "--socket") == 0 && i + 1 < argc) {
            opts.socket_path = argv[++i];
        } else if (strcmp(argv[i], "--screenshot") == 0 && i + 1 < argc) {
            opts.screenshot_path = argv[++i];
        } else if (strcmp(argv[i], "--headless") == 0) {
            opts.headless = 1;
        } else {
            fprintf(stderr, "%s: unknown option: %s\n", TC_TPD_NAME, argv[i]);
            return 1;
        }
    }

    return tc_ui_run(&opts);
}
