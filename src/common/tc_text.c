/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
#include "tc_text.h"

#include <string.h>

static char fold_latin_cp(uint32_t cp) {
    /* Latin-1 Supplement (U+00C0..U+00FF) */
    if (cp >= 0xC0 && cp <= 0xC5) return 'a';
    if (cp == 0xC6) return 'a';
    if (cp == 0xC7) return 'c';
    if (cp >= 0xC8 && cp <= 0xCB) return 'e';
    if (cp >= 0xCC && cp <= 0xCF) return 'i';
    if (cp == 0xD0) return 'd';
    if (cp == 0xD1) return 'n';
    if ((cp >= 0xD2 && cp <= 0xD6) || cp == 0xD8) return 'o';
    if (cp >= 0xD9 && cp <= 0xDC) return 'u';
    if (cp == 0xDD) return 'y';
    if (cp == 0xDF) return 's';
    if (cp >= 0xE0 && cp <= 0xE5) return 'a';
    if (cp == 0xE6) return 'a';
    if (cp == 0xE7) return 'c';
    if (cp >= 0xE8 && cp <= 0xEB) return 'e';
    if (cp >= 0xEC && cp <= 0xEF) return 'i';
    if (cp == 0xF0) return 'd';
    if (cp == 0xF1) return 'n';
    if ((cp >= 0xF2 && cp <= 0xF6) || cp == 0xF8) return 'o';
    if (cp >= 0xF9 && cp <= 0xFC) return 'u';
    if (cp == 0xFD || cp == 0xFF) return 'y';

    /* Common Latin Extended-A (U+0100..U+017F) */
    if (cp >= 0x100 && cp <= 0x105) return 'a';
    if (cp >= 0x106 && cp <= 0x10D) return 'c';
    if (cp >= 0x10E && cp <= 0x111) return 'd';
    if (cp >= 0x112 && cp <= 0x11B) return 'e';
    if (cp >= 0x11C && cp <= 0x123) return 'g';
    if (cp >= 0x124 && cp <= 0x127) return 'h';
    if (cp >= 0x128 && cp <= 0x131) return 'i';
    if (cp >= 0x134 && cp <= 0x135) return 'j';
    if (cp >= 0x136 && cp <= 0x138) return 'k';
    if (cp >= 0x139 && cp <= 0x142) return 'l';
    if (cp >= 0x143 && cp <= 0x14B) return 'n';
    if (cp >= 0x14C && cp <= 0x151) return 'o';
    if (cp == 0x152 || cp == 0x153) return 'o';
    if (cp >= 0x154 && cp <= 0x159) return 'r';
    if (cp >= 0x15A && cp <= 0x161) return 's';
    if (cp >= 0x162 && cp <= 0x167) return 't';
    if (cp >= 0x168 && cp <= 0x173) return 'u';
    if (cp >= 0x174 && cp <= 0x175) return 'w';
    if (cp >= 0x176 && cp <= 0x178) return 'y';
    if (cp >= 0x179 && cp <= 0x17E) return 'z';

    return 0;
}

size_t tc_search_fold(const char *src, char *dst, size_t dst_cap) {
    size_t i = 0;
    size_t o = 0;

    if (dst == NULL || dst_cap == 0) {
        return 0;
    }
    if (src == NULL) {
        dst[0] = '\0';
        return 0;
    }

    while (src[i] != '\0' && o + 1 < dst_cap) {
        unsigned char c = (unsigned char)src[i];

        if (c < 0x80) {
            if (c >= 'A' && c <= 'Z') {
                c = (unsigned char)(c + ('a' - 'A'));
            }
            dst[o++] = (char)c;
            i++;
        } else if ((c & 0xE0) == 0xC0 && src[i + 1] != '\0' &&
                   (((unsigned char)src[i + 1]) & 0xC0) == 0x80) {
            unsigned char c1 = (unsigned char)src[i + 1];
            uint32_t cp = (((uint32_t)(c & 0x1F)) << 6) | (uint32_t)(c1 & 0x3F);
            char folded = fold_latin_cp(cp);
            if (folded != 0) {
                dst[o++] = folded;
            } else if (o + 2 < dst_cap) {
                dst[o++] = (char)c;
                dst[o++] = (char)c1;
            } else {
                break;
            }
            i += 2;
        } else {
            /* Pass through other bytes (UTF-8 multi-byte / Vietnamese / CJK). */
            dst[o++] = (char)c;
            i++;
        }
    }

    dst[o] = '\0';
    return o;
}

uint64_t tc_hash64_init(void) {
    return UINT64_C(14695981039346656037);
}

uint64_t tc_hash64_update(uint64_t h, const void *data, size_t len) {
    const unsigned char *p = (const unsigned char *)data;
    size_t i;
    for (i = 0; i < len; i++) {
        h ^= (uint64_t)p[i];
        h *= UINT64_C(1099511628211);
    }
    return h;
}
