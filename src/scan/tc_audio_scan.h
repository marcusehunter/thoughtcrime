/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#ifndef TC_AUDIO_SCAN_H
#define TC_AUDIO_SCAN_H

/*
 * Single-file audio scanner: format detection, tag extraction, tag-independent
 * 64-bit Track ID hashing, EBU R128 loudness measurement, and mood estimation.
 * Never modifies input files.
 */

#include "platform/tc_platform.h"
#include "scan/tc_id3.h"

/* Scans path into *out_meta. Returns TC_OK on valid audio file, else error. */
tc_status tc_scan_file(const char *path, tc_meta *out_meta);
/* Scan an in-memory MP3, WAV or FLAC file. */
tc_status tc_scan_memory(const uint8_t *data, size_t size, uint8_t format, tc_meta *out_meta);

/* Returns TC_FMT_* for a filename extension (case-insensitive), or TC_FMT_UNKNOWN. */
uint8_t tc_detect_format_ext(const char *path);

#endif /* TC_AUDIO_SCAN_H */
