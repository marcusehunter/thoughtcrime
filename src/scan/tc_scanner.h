/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#ifndef TC_SCANNER_H
#define TC_SCANNER_H

/*
 * Directory scanner and atomic library publisher for mom.
 * Skips unchanged files using the previously published "current" library.
 * Publishes library-N.tclib atomically, then atomically updates "current".
 */

#include "platform/tc_platform.h"

#include <stdint.h>

typedef struct tc_scan_stats {
    uint32_t scanned;
    uint32_t reused;
    uint32_t skipped_errors;
    uint32_t total_tracks;
    uint32_t generation;
} tc_scan_stats;

/* Progress is reported on the scanning thread, after each audio file. */
typedef void (*tc_scan_progress_fn)(const tc_scan_stats *stats, void *userdata);
tc_status tc_scan_directory_progress(const char *music_dir, const char *state_dir,
                                     tc_scan_stats *out_stats,
                                     tc_scan_progress_fn progress, void *userdata);

tc_status tc_scan_directory(const char *music_dir, const char *state_dir,
                            tc_scan_stats *out_stats);

#endif /* TC_SCANNER_H */
