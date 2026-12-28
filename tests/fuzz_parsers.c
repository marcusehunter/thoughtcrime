/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "common/tc_config.h"
#include "common/tc_library.h"
#include "daemon/tc_protocol.h"
#include "scan/tc_id3.h"
#include "scan/tc_audio_scan.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    tc_meta meta;
    tc_library lib;
    tc_player_state state;
    tc_proto_result reply;
    tc_config cfg;
    char line[TC_PROTO_LINE_MAX];
    size_t start, end, n;
    FILE *fp;

    if (size > 1024u * 1024u) return 0;
    tc_meta_init(&meta);
    tc_id3_parse(data, size, &meta, &start, &end);
    if (size <= 65536u && size >= 4u) {
        if (!memcmp(data, "fLaC", 4))
            (void)tc_scan_memory(data, size, TC_FMT_FLAC, &meta);
        else if (!memcmp(data, "RIFF", 4))
            (void)tc_scan_memory(data, size, TC_FMT_WAV, &meta);
        else if (!memcmp(data, "ID3", 3))
            (void)tc_scan_memory(data, size, TC_FMT_MP3, &meta);
    }
    if (tc_library_open_buffer(data, size, &lib) == TC_OK) {
        uint32_t i;
        for (i = 0; i < lib.track_count && i < 64u; i++) {
            tc_track_rec track;
            if (tc_library_get_track(&lib, i, &track) == TC_OK)
                (void)tc_library_str(&lib, track.path_str);
        }
        tc_library_close(&lib);
    }
    n = size < sizeof(line) - 1u ? size : sizeof(line) - 1u;
    if (n) memcpy(line, data, n);
    line[n] = '\0';
    tc_state_defaults(&state);
    tc_proto_handle(&state, line, NULL, NULL, &reply);

    fp = tmpfile();
    if (fp != NULL) {
        if (size) (void)fwrite(data, 1, size, fp);
        rewind(fp);
        tc_config_defaults(&cfg);
        (void)tc_config_read_moth(&cfg, fp, "<fuzz>", NULL, NULL, NULL);
        rewind(fp);
        (void)tc_config_read_moods(&cfg, fp, "<fuzz>", NULL, NULL, NULL);
        fclose(fp);
    }
    return 0;
}
