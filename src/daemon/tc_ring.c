/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "daemon/tc_ring.h"

#include <stdlib.h>
#include <string.h>

static size_t next_pow2(size_t n) {
    size_t p = 1;
    while (p < n && p < ((size_t)1 << (sizeof(size_t) * 8 - 1))) {
        p <<= 1;
    }
    return p;
}

int tc_ring_init(tc_ring *r, size_t min_frames, uint32_t channels) {
    size_t min_samples;
    size_t cap;

    if (r == NULL || min_frames == 0 || channels == 0) {
        return 0;
    }
    memset(r, 0, sizeof(*r));
    if (min_frames > SIZE_MAX / channels) {
        return 0;
    }
    min_samples = min_frames * channels;
    cap = next_pow2(min_samples);
    if (cap < min_samples || cap > SIZE_MAX / sizeof(float)) {
        return 0;
    }
    r->buf = (float *)calloc(cap, sizeof(float));
    if (r->buf == NULL) {
        return 0;
    }
    r->cap_samples = cap;
    r->mask = cap - 1u;
    r->channels = channels;
    atomic_init(&r->write_pos, 0);
    atomic_init(&r->read_pos, 0);
    return 1;
}

void tc_ring_free(tc_ring *r) {
    if (r == NULL) return;
    free(r->buf);
    memset(r, 0, sizeof(*r));
}

void tc_ring_reset(tc_ring *r) {
    if (r == NULL) return;
    atomic_store_explicit(&r->read_pos, 0, memory_order_release);
    atomic_store_explicit(&r->write_pos, 0, memory_order_release);
}

size_t tc_ring_avail_read(const tc_ring *r) {
    size_t w, rd;
    if (r == NULL || r->channels == 0) return 0;
    w = atomic_load_explicit(&r->write_pos, memory_order_acquire);
    rd = atomic_load_explicit(&r->read_pos, memory_order_acquire);
    return (w - rd) / r->channels;
}

size_t tc_ring_avail_write(const tc_ring *r) {
    size_t w, rd, used;
    if (r == NULL || r->channels == 0) return 0;
    w = atomic_load_explicit(&r->write_pos, memory_order_acquire);
    rd = atomic_load_explicit(&r->read_pos, memory_order_acquire);
    used = w - rd;
    if (used >= r->cap_samples) return 0;
    return (r->cap_samples - used) / r->channels;
}

size_t tc_ring_write(tc_ring *r, const float *src, size_t frames) {
    size_t avail, to_write, samples, w, idx, first;
    if (r == NULL || src == NULL || frames == 0 || r->buf == NULL) return 0;

    avail = tc_ring_avail_write(r);
    to_write = (frames < avail) ? frames : avail;
    if (to_write == 0) return 0;

    samples = to_write * r->channels;
    w = atomic_load_explicit(&r->write_pos, memory_order_relaxed);
    idx = w & r->mask;
    first = r->cap_samples - idx;
    if (first > samples) first = samples;

    memcpy(r->buf + idx, src, first * sizeof(float));
    if (samples > first) {
        memcpy(r->buf, src + first, (samples - first) * sizeof(float));
    }
    atomic_store_explicit(&r->write_pos, w + samples, memory_order_release);
    return to_write;
}

size_t tc_ring_read(tc_ring *r, float *dst, size_t frames) {
    size_t avail, to_read, samples, rd, idx, first;
    if (r == NULL || dst == NULL || frames == 0 || r->buf == NULL) return 0;

    avail = tc_ring_avail_read(r);
    to_read = (frames < avail) ? frames : avail;
    if (to_read == 0) return 0;

    samples = to_read * r->channels;
    rd = atomic_load_explicit(&r->read_pos, memory_order_relaxed);
    idx = rd & r->mask;
    first = r->cap_samples - idx;
    if (first > samples) first = samples;

    memcpy(dst, r->buf + idx, first * sizeof(float));
    if (samples > first) {
        memcpy(dst + first, r->buf, (samples - first) * sizeof(float));
    }
    atomic_store_explicit(&r->read_pos, rd + samples, memory_order_release);
    return to_read;
}
