#include "port/text3d.h"

#include <string.h>

#include <SDL3/SDL.h>

#include "port/ar_strings.inc"

static bool nw_text3d_ar_enabled;

void nw_text3d_set_arabic(bool enabled)
{
    nw_text3d_ar_enabled = enabled;
}

bool nw_text3d_arabic(void)
{
    return nw_text3d_ar_enabled;
}

static bool nw_ar_byte_valid(unsigned char b)
{
    return (nw_ar_valid_bytes[b >> 3] & (1u << (b & 7))) != 0u;
}

static bool nw_ar_is_valid_utf8_high(const unsigned char *s)
{
    bool has_high = false;
    while (*s) {
        if (*s < 0x80u) {
            if (*s < 0x20u) {
                return false;
            }
            s++;
        } else if ((*s & 0xE0u) == 0xC0u) {
            if (*s < 0xC2u || (s[1] & 0xC0u) != 0x80u) {
                return false;
            }
            has_high = true;
            s += 2;
        } else if ((*s & 0xF0u) == 0xE0u) {
            if ((s[1] & 0xC0u) != 0x80u || (s[2] & 0xC0u) != 0x80u) {
                return false;
            }
            has_high = true;
            s += 3;
        } else if ((*s & 0xF8u) == 0xF0u) {
            if (*s > 0xF4u || (s[1] & 0xC0u) != 0x80u || (s[2] & 0xC0u) != 0x80u || (s[3] & 0xC0u) != 0x80u) {
                return false;
            }
            has_high = true;
            s += 4;
        } else {
            return false;
        }
    }
    return has_high;
}

const char *nw_port_ar(const char *en)
{
    if (!nw_text3d_ar_enabled || !en) {
        return en;
    }
    size_t lo = 0, hi = SDL_arraysize(nw_ar_strings);
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        int cmp = strcmp(nw_ar_strings[mid].en, en);
        if (cmp < 0) {
            lo = mid + 1;
        } else if (cmp > 0) {
            hi = mid;
        } else {
            return nw_ar_strings[mid].ar;
        }
    }
    return en;
}

/* Uppercase Latin-1 characters in the original Text3D glyph encoding. */
static unsigned char nw_text3d_glyph(Uint32 c)
{
    static const unsigned char accents[] = {
        0xb7, 0xb5, 0xb6, 0xc7, 0x8e, 0, 0, 0x80,
        0xd4, 0x90, 0xd2, 0xd3, 0xde, 0xd6, 0xd7, 0xd8,
        0, 0xa5, 0xe3, 0xe0, 0xe2, 0xe5, 0x99, 0,
        0, 0xeb, 0xe9, 0xea, 0x9a,
    };
    if (c >= 0x20 && c <= 0x7e && c != '#') {
        return (unsigned char)c;
    }
    if (c >= 0xc0 && c - 0xc0 < SDL_arraysize(accents)) {
        return accents[c - 0xc0];
    }
    switch (c) {
        case 0xa1: return 0xad; /* ¡ */
        case 0xbf: return 0xa8; /* ¿ */
        case 0xba: return 0xf8; /* º */
        default: return 0;
    }
}

bool nw_text3d_encode(const char *text, char *out, size_t size)
{
    if (!text || !size) return false;
    /* Pre-encoded Arabic visual-order strings carry raw bytes in 0x01..0x17 and 0x7F..0xFF. */
    if (nw_text3d_ar_enabled) {
        const unsigned char *s = (const unsigned char *)text;
        bool has_ar_byte = false;
        bool all_valid = true;
        size_t len = 0;
        for (; s[len]; len++) {
            unsigned char b = s[len];
            if (b < 0x20u || b >= 0x7Fu) {
                has_ar_byte = true;
            }
            if (b != '#' && !nw_ar_byte_valid(b)) {
                all_valid = false;
                break;
            }
        }
        if (has_ar_byte && all_valid && !nw_ar_is_valid_utf8_high(s)) {
            if (len == 0 || len >= size) {
                return false;
            }
            memcpy(out, s, len + 1);
            return true;
        }
    }
    size_t n = 0;
    while (*text) {
        Uint32 c = SDL_StepUTF8(&text, NULL);
        if (c == 0xdf) { /* Uppercase sharp S is SS in the original font. */
            if (n + 2 >= size) {
                return false;
            }
            out[n++] = 'S';
            out[n++] = 'S';
            continue;
        }
        if ((c >= 'a' && c <= 'z') || (c >= 0xe0 && c <= 0xfe && c != 0xf7)) {
            c -= 0x20;
        }
        unsigned char glyph = nw_text3d_glyph(c);
        if (!glyph || n + 1 >= size) {
            return false;
        }
        out[n++] = (char)glyph;
    }
    out[n] = '\0';
    return n != 0;
}
