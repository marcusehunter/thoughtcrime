/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "common/tc_version.h"
#include "platform/tc_platform.h"
#include "scan/tc_scanner.h"

#include <stdio.h>
#include <string.h>

static void scan_progress(const tc_scan_stats *stats, void *userdata) {
    uint64_t total = (uint64_t)stats->scanned + stats->reused + stats->skipped_errors;
    (void)userdata;
    if (total == 1 || total % 25 == 0) {
        fprintf(stderr, "mom: %llu files processed (%u scanned, %u reused, %u skipped)\n",
                (unsigned long long)total, stats->scanned, stats->reused,
                stats->skipped_errors);
        fflush(stderr);
    }
}

int main(int argc, char **argv) {
    const char *music_dir = NULL;
    const char *state_dir = NULL;
    char default_state[4096];
    tc_scan_stats stats;
    tc_status st;
    int i;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--version") == 0) {
            puts(TC_MOM_NAME " " TC_VERSION);
            return 0;
        }
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            puts("Usage: " TC_MOM_NAME " [--scan <music_dir> [--out <state_dir>] | --version | --help]");
            puts(TC_APP_NAME " Ministry of Metadata (library scanner).");
            return 0;
        }
        if (strcmp(argv[i], "--scan") == 0 && i + 1 < argc) {
            music_dir = argv[++i];
        } else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) {
            state_dir = argv[++i];
        } else {
            fprintf(stderr, "%s: unknown option: %s\n", TC_MOM_NAME, argv[i]);
            return 1;
        }
    }

    if (music_dir == NULL) {
        puts(TC_MOM_NAME " " TC_VERSION);
        return 0;
    }

    if (state_dir == NULL) {
        if (tc_state_dir(default_state, sizeof(default_state)) != TC_OK) {
            fprintf(stderr, "%s: cannot determine state directory\n",
                    TC_MOM_NAME);
            return 1;
        }
        state_dir = default_state;
    }

    st = tc_scan_directory_progress(music_dir, state_dir, &stats, scan_progress, NULL);
    if (st != TC_OK) {
        fprintf(stderr, "%s: scan failed: %s\n",
                TC_MOM_NAME, tc_status_str(st));
        return 1;
    }
    printf("library-%u.tclib: %u tracks (%u scanned, %u reused, %u skipped)\n",
           stats.generation, stats.total_tracks, stats.scanned, stats.reused,
           stats.skipped_errors);
    return 0;
}
