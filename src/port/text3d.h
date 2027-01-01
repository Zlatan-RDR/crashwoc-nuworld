#ifndef NUWORLD_PORT_TEXT3D_H
#define NUWORLD_PORT_TEXT3D_H

#include <stdbool.h>
#include <stddef.h>

/* Encode plain UTF-8 using the original font's uppercase glyphs. */
bool nw_text3d_encode(const char *text, char *out, size_t size);

/* Enable single-byte Arabic Font3DTab (>59 entries) passthrough and lookup. */
void nw_text3d_set_arabic(bool enabled);
bool nw_text3d_arabic(void);
const char *nw_port_ar(const char *en);

#endif
