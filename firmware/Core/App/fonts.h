#ifndef FONTS_H
#define FONTS_H
#include <stdint.h>
typedef struct { uint16_t cp; uint8_t w, h; int8_t xo, yo; uint8_t adv; uint32_t off; } glyph_t;
typedef struct { const glyph_t *g; uint16_t n; const uint8_t *bmp; uint8_t height, ascent; } font_t;
extern const font_t font_s, font_m, font_l, font_xl;
#endif
