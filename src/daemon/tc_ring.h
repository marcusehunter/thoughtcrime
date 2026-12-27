/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#ifndef TC_RING_H
#define TC_RING_H

/*
 * Lock-free single-producer, single-consumer (SPSC) float ring buffer.
 * Uses ISO C11 <stdatomic.h> acquire/release ordering: zero mutexes and zero
 * allocation in read/write paths (safe for real-time audio callback).
 *
 * Capacity is rounded up to a power of two in samples (frames * channels).
 */

#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>

typedef struct tc_ring {
    float *buf;
    size_t cap_samples;  /* power of two */
    size_t mask;         /* cap_samples - 1 */
    uint32_t channels;
    atomic_size_t write_pos;
    atomic_size_t read_pos;
} tc_ring;

/* Allocates buffer for at least min_frames of interleaved channels. */
int tc_ring_init(tc_ring *r, size_t min_frames, uint32_t channels);
void tc_ring_free(tc_ring *r);

/* Clears buffer (call only when producer/consumer agree or audio paused). */
void tc_ring_reset(tc_ring *r);

/* Returns frames currently readable / writable. */
size_t tc_ring_avail_read(const tc_ring *r);
size_t tc_ring_avail_write(const tc_ring *r);

/* Producer: writes up to frames interleaved samples. Returns frames written. */
size_t tc_ring_write(tc_ring *r, const float *src, size_t frames);

/* Consumer: reads up to frames interleaved samples. Returns frames read. */
size_t tc_ring_read(tc_ring *r, float *dst, size_t frames);

#endif /* TC_RING_H */
