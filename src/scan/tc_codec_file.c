/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "scan/tc_codec_file.h"
#include "platform/tc_platform.h"

#include <stdio.h>

static int stream_read(void *stream, unsigned char *buf, int size) {
    FILE *file = (FILE *)stream;
    size_t count = fread(buf, 1, (size_t)size, file);
    return count == 0 && ferror(file) ? -1 : (int)count;
}

static int stream_seek(void *stream, opus_int64 offset, int origin) {
    return tc_file_seek((FILE *)stream, (int64_t)offset, origin);
}

static opus_int64 stream_tell(void *stream) {
    return (opus_int64)tc_file_tell((FILE *)stream);
}

static int stream_close(void *stream) {
    return fclose((FILE *)stream);
}

OggOpusFile *tc_opus_open(const char *path, int *error) {
    static const OpusFileCallbacks callbacks = {
        stream_read, stream_seek, stream_tell, stream_close
    };
    FILE *file = tc_file_open(path, "rb");
    OggOpusFile *result;
    if (file == NULL) {
        if (error != NULL) *error = OP_EREAD;
        return NULL;
    }
    result = op_open_callbacks(file, &callbacks, NULL, 0, error);
    if (result == NULL) fclose(file);
    return result;
}
