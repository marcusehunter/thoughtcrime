/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#ifndef TC_TEXT_H
#define TC_TEXT_H

/*
 * Text utilities for Thoughtcrime library indexing and track hashing.
 * Pure ISO C11, no OS dependencies, safe on Cardputer.
 */

#include <stddef.h>
#include <stdint.h>

/*
 * Writes a lowercase, accent-folded UTF-8 copy of src into dst (up to dst_cap
 * bytes including the trailing NUL). Handles ASCII uppercase and common Latin-1
 * / Latin Extended-A diacritics; passes other UTF-8 bytes through unchanged.
 * Returns the length written (excluding NUL), or 0 if dst_cap == 0.
 */
size_t tc_search_fold(const char *src, char *dst, size_t dst_cap);

/* FNV-1a 64-bit hash helpers for deterministic Track IDs. */
uint64_t tc_hash64_init(void);
uint64_t tc_hash64_update(uint64_t h, const void *data, size_t len);

#endif /* TC_TEXT_H */
