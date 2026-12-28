/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "common/tc_library.h"
#include "platform/tc_platform.h"
#include "ui/tc_model.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int compare_times(const void *a, const void *b) {
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

int main(int argc, char **argv) {
    tc_library_builder builder;
    tc_library lib;
    tc_ui_model model;
    tc_track_rec track;
    uint64_t samples[30], start, end;
    uint32_t i;
    if (argc != 2) {
        fprintf(stderr, "Usage: thoughtcrime-bench <temporary-library-path>\n");
        return 1;
    }
    if (tc_lib_builder_init(&builder) != TC_OK) return 1;
    memset(&track, 0, sizeof(track));
    if (tc_lib_builder_intern(&builder, "Signal", &track.title_str) != TC_OK ||
        tc_lib_builder_intern(&builder, "Synth Artist", &track.artist_str) != TC_OK ||
        tc_lib_builder_intern(&builder, "signal synth artist", &track.search_str) != TC_OK)
        goto fail;
    for (i = 0; i < 10000u; i++) {
        track.track_id = (uint64_t)i + 1u;
        if (tc_lib_builder_add_track(&builder, &track) != TC_OK) goto fail;
    }
    if (tc_lib_builder_write_file(&builder, argv[1]) != TC_OK) goto fail;
    tc_lib_builder_free(&builder);
    if (tc_library_open_file(argv[1], &lib) != TC_OK) return 1;
    tc_model_init(&model, 960, 600);
    for (i = 0; i < 30u; i++) {
        tc_model_set_search(&model, (i & 1u) ? "signal synth" : "artist signal");
        if (tc_monotonic_ns(&start) != TC_OK ||
            tc_model_refilter(&model, &lib) != TC_OK ||
            tc_monotonic_ns(&end) != TC_OK) {
            tc_model_free(&model);
            tc_library_close(&lib);
            return 1;
        }
        samples[i] = end - start;
    }
    qsort(samples, 30, sizeof(samples[0]), compare_times);
    printf("10,000-track search: median %.2f ms, p95 %.2f ms, target <30 ms (%s)\n",
           (double)samples[14] / 1e6, (double)samples[28] / 1e6,
           samples[28] < 30000000u ? "met on this host" : "missed on this host");
    tc_model_free(&model);
    tc_library_close(&lib);
    (void)tc_file_remove(argv[1]);
    return 0;
fail:
    tc_lib_builder_free(&builder);
    return 1;
}
