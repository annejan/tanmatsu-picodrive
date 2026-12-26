// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Functions PicoDrive links against that this port has no use for: Ogg
// music of Sega CD discs (no Sega CD here), and gzfread(), which is not in
// the zlib that PicoDrive carries but is used by its VGM player.

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <zlib/zlib.h>

int ogg_get_length(void* f) {
    (void)f;
    return 0;
}

void ogg_start_play(void* f, int sample_offset) {
    (void)f;
    (void)sample_offset;
}

void ogg_stop_play(void) {}

void ogg_update(int32_t* buffer, int length, int stereo) {
    (void)buffer;
    (void)length;
    (void)stereo;
}

size_t gzfread(void* buf, size_t size, size_t nitems, gzFile file) {
    if (size == 0 || nitems == 0) {
        return 0;
    }
    const int got = gzread(file, buf, (unsigned)(size * nitems));
    return got <= 0 ? 0 : (size_t)got / size;
}
