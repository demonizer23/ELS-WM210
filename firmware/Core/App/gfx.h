/* Лёгкая графика без кадрового буфера.
 * Экран каждый кадр описывается списком примитивов; рендерер сравнивает его с прошлым кадром
 * и перерисовывает только изменившиеся области полосами по 16 строк через DMA. */
#ifndef GFX_H
#define GFX_H
#include "app_config.h"
#include "fonts.h"

#define RGB(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

enum { AL_L = 0, AL_C = 1, AL_R = 2, AL_T = 4 };

void     gfx_init(void);
void     gfx_begin(void);
void     gfx_end(void);                  /* сравнить и вывести */
void     gfx_invalidate(void);           /* следующий кадр — целиком */
void     gfx_clip(int x, int y, int w, int h);
void     gfx_noclip(void);
void     gfx_fill(int x, int y, int w, int h, uint16_t c, int r);
void     gfx_grad(int x, int y, int w, int h, uint16_t top, uint16_t bot, int r);
void     gfx_frame(int x, int y, int w, int h, uint16_t c, int r, int t);
void     gfx_text(int x, int y, int w, int h, const font_t *f, uint16_t c, int align, const char *s);
void     gfx_textf(int x, int y, int w, int h, const font_t *f, uint16_t c, int align, const char *fmt, ...);
int      gfx_text_w(const font_t *f, const char *s);
uint16_t gfx_mix(uint16_t a, uint16_t b, uint8_t k);   /* k=0 -> a, 255 -> b */

#endif
