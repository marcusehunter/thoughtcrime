/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#ifndef TC_SCANNER_H
#define TC_SCANNER_H

/*
 * Directory scanner and atomic library publisher for recdep.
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

tc_status tc_scan_directory(const char *music_dir, const char *state_dir,
                            tc_scan_stats *out_stats);

#endif /* TC_SCANNER_H */
