/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#ifndef TC_CODEC_FILE_H
#define TC_CODEC_FILE_H

#include <opusfile.h>

/* Opens a UTF-8 path. The decoder owns the file on success. */
OggOpusFile *tc_opus_open(const char *path, int *error);

#endif
