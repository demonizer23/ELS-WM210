#include <stddef.h>
#include <string.h>
#include <stdarg.h>
#include <stdio.h>
#include <math.h>
#include "gfx.h"
#include "hw.h"

#define MAX_ITEMS  220
#define POOL       5000
#define SH         16
#define MAX_DIRTY  24

enum { GI_FILL, GI_GRAD, GI_FRAME, GI_TEXT };

typedef struct {
    uint8_t  type, align, r, t;
    int16_t  x, y, w, h;
    uint16_t c1, c2;
    const font_t *f;
    uint16_t txt;
    int16_t  bx0, by0, bx1, by1;    /* видимые границы (с учётом клипа), [x0,x1) */
    int16_t  cx0, cy0, cx1, cy1;    /* клип */
    uint32_t hash;
} gitem_t;

typedef struct { int16_t x0, y0, x1, y1; uint32_t hash; } gsig_t;
typedef struct { int16_t x0, y0, x1, y1; } rect_t;

static gitem_t it[MAX_ITEMS];
static gsig_t  prev[MAX_ITEMS];
static int     n_it, n_prev;
static char    pool[POOL];
static int     pool_n;
static rect_t  clip;
static rect_t  dirty[MAX_DIRTY];
static int     n_dirty;
static bool    full;
static uint16_t sbuf[2][LCD_W * SH];
static int     sb;

/* ---------------- утилиты ---------------- */
uint16_t gfx_mix(uint16_t a, uint16_t b, uint8_t k)
{
    uint32_t bg = (a | ((uint32_t)a << 16)) & 0x07E0F81Fu;
    uint32_t fg = (b | ((uint32_t)b << 16)) & 0x07E0F81Fu;
    uint32_t k5 = (k + 4) >> 3;
    uint32_t r = ((((fg - bg) * k5) >> 5) + bg) & 0x07E0F81Fu;
    return (uint16_t)(r | (r >> 16));
}

static uint32_t fnv(uint32_t h, const void *d, int n)
{
    const uint8_t *p = d;
    while (n--) { h ^= *p++; h *= 16777619u; }
    return h;
}

static int utf8_next(const char **s)
{
    const uint8_t *p = (const uint8_t *)*s;
    int c = *p;
    if (!c) return 0;
    if (c < 0x80) { *s += 1; return c; }
    if ((c & 0xE0) == 0xC0 && p[1]) { *s += 2; return ((c & 0x1F) << 6) | (p[1] & 0x3F); }
    if ((c & 0xF0) == 0xE0 && p[1] && p[2]) {
        *s += 3; return ((c & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F);
    }
    *s += 1;
    return '?';
}

static const glyph_t *glyph(const font_t *f, int cp)
{
    int lo = 0, hi = f->n - 1;
    while (lo <= hi) {
        int m = (lo + hi) >> 1;
        if (f->g[m].cp == cp) return &f->g[m];
        if (f->g[m].cp < cp) lo = m + 1; else hi = m - 1;
    }
    return cp == '?' ? 0 : glyph(f, '?');
}

int gfx_text_w(const font_t *f, const char *s)
{
    int w = 0, cp;
    while ((cp = utf8_next(&s))) { const glyph_t *g = glyph(f, cp); if (g) w += g->adv; }
    return w;
}

/* ---------------- построение списка ---------------- */
void gfx_init(void) { full = true; n_prev = 0; }
void gfx_invalidate(void) { full = true; }

void gfx_begin(void)
{
    n_it = 0;
    pool_n = 0;
    gfx_noclip();
}

void gfx_clip(int x, int y, int w, int h) { clip = (rect_t){ (int16_t)x, (int16_t)y, (int16_t)(x + w), (int16_t)(y + h) }; }
void gfx_noclip(void) { clip = (rect_t){ 0, 0, LCD_W, LCD_H }; }

static gitem_t *add(uint8_t type, int x, int y, int w, int h)
{
    if (n_it >= MAX_ITEMS || w <= 0 || h <= 0) return 0;
    gitem_t *g = &it[n_it];
    memset(g, 0, sizeof *g);
    g->type = type; g->x = (int16_t)x; g->y = (int16_t)y; g->w = (int16_t)w; g->h = (int16_t)h;
    g->txt = 0xFFFF;
    g->cx0 = clip.x0; g->cy0 = clip.y0; g->cx1 = clip.x1; g->cy1 = clip.y1;
    g->bx0 = (int16_t)(x > clip.x0 ? x : clip.x0);
    g->by0 = (int16_t)(y > clip.y0 ? y : clip.y0);
    g->bx1 = (int16_t)(x + w < clip.x1 ? x + w : clip.x1);
    g->by1 = (int16_t)(y + h < clip.y1 ? y + h : clip.y1);
    if (g->bx0 < 0) g->bx0 = 0;
    if (g->by0 < 0) g->by0 = 0;
    if (g->bx1 > LCD_W) g->bx1 = LCD_W;
    if (g->by1 > LCD_H) g->by1 = LCD_H;
    if (g->bx0 >= g->bx1 || g->by0 >= g->by1) return 0;
    n_it++;
    return g;
}

static void seal(gitem_t *g)
{
    uint32_t h = 2166136261u;
    h = fnv(h, g, offsetof(gitem_t, txt));
    h = fnv(h, &g->bx0, 16);
    if (g->txt != 0xFFFF) h = fnv(h, pool + g->txt, (int)strlen(pool + g->txt));
    g->hash = h;
}

void gfx_fill(int x, int y, int w, int h, uint16_t c, int r)
{
    gitem_t *g = add(GI_FILL, x, y, w, h);
    if (!g) return;
    g->c1 = c; g->r = (uint8_t)r;
    seal(g);
}

void gfx_grad(int x, int y, int w, int h, uint16_t top, uint16_t bot, int r)
{
    gitem_t *g = add(GI_GRAD, x, y, w, h);
    if (!g) return;
    g->c1 = top; g->c2 = bot; g->r = (uint8_t)r;
    seal(g);
}

void gfx_frame(int x, int y, int w, int h, uint16_t c, int r, int t)
{
    gitem_t *g = add(GI_FRAME, x, y, w, h);
    if (!g) return;
    g->c1 = c; g->r = (uint8_t)r; g->t = (uint8_t)t;
    seal(g);
}

void gfx_text(int x, int y, int w, int h, const font_t *f, uint16_t c, int align, const char *s)
{
    if (!s || !*s) return;
    int n = (int)strlen(s) + 1;
    if (pool_n + n > POOL) return;
    gitem_t *g = add(GI_TEXT, x, y, w, h);
    if (!g) return;
    memcpy(pool + pool_n, s, (size_t)n);
    g->txt = (uint16_t)pool_n;
    pool_n += n;
    g->c1 = c; g->f = f; g->align = (uint8_t)align;
    seal(g);
}

void gfx_textf(int x, int y, int w, int h, const font_t *f, uint16_t c, int align, const char *fmt, ...)
{
    char b[96];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    gfx_text(x, y, w, h, f, c, align, b);
}

/* ---------------- растеризация в полосу ---------------- */
typedef struct { int x0, y0, x1, y1, w; uint16_t *p; } strip_t;

static inline uint8_t corner_cov(float dx, float dy, float r)
{
    float d = sqrtf(dx * dx + dy * dy);
    float c = r - d + 0.5f;
    if (c <= 0) return 0;
    if (c >= 1) return 255;
    return (uint8_t)(c * 255.0f);
}

/* покрытие скруглённого прямоугольника в пикселе (px,py) */
static uint8_t rr_cov(int px, int py, int x, int y, int w, int h, int r)
{
    if (px < x || py < y || px >= x + w || py >= y + h) return 0;
    if (r <= 0) return 255;
    float fx = (float)px + 0.5f, fy = (float)py + 0.5f;
    float cx = -1, cy = -1;
    if (fx < x + r) cx = (float)(x + r) - fx; else if (fx > x + w - r) cx = fx - (float)(x + w - r);
    if (fy < y + r) cy = (float)(y + r) - fy; else if (fy > y + h - r) cy = fy - (float)(y + h - r);
    if (cx < 0 || cy < 0) return 255;
    return corner_cov(cx, cy, (float)r);
}

static void draw_item(const gitem_t *g, const strip_t *s)
{
    int x0 = g->bx0 > s->x0 ? g->bx0 : s->x0;
    int y0 = g->by0 > s->y0 ? g->by0 : s->y0;
    int x1 = g->bx1 < s->x1 ? g->bx1 : s->x1;
    int y1 = g->by1 < s->y1 ? g->by1 : s->y1;
    if (x0 >= x1 || y0 >= y1) return;

    if (g->type == GI_TEXT) {
        const font_t *f = g->f;
        const char *str = pool + g->txt;
        int tw = gfx_text_w(f, str);
        int pen = g->x;
        if ((g->align & 3) == AL_C) pen = g->x + (g->w - tw) / 2;
        else if ((g->align & 3) == AL_R) pen = g->x + g->w - tw;
        int ty = (g->align & AL_T) ? g->y : g->y + (g->h - f->height) / 2;
        int cp;
        while ((cp = utf8_next(&str))) {
            const glyph_t *gl = glyph(f, cp);
            if (!gl) continue;
            int gx = pen + gl->xo, gy = ty + gl->yo;
            pen += gl->adv;
            if (gx >= x1 || gx + gl->w <= x0 || gy >= y1 || gy + gl->h <= y0) continue;
            int rb = (gl->w + 1) >> 1;
            const uint8_t *bm = f->bmp + gl->off;
            int ya = gy > y0 ? gy : y0, yb = gy + gl->h < y1 ? gy + gl->h : y1;
            int xa = gx > x0 ? gx : x0, xb = gx + gl->w < x1 ? gx + gl->w : x1;
            for (int py = ya; py < yb; py++) {
                const uint8_t *row = bm + (py - gy) * rb;
                uint16_t *d = s->p + (py - s->y0) * s->w - s->x0;
                for (int px = xa; px < xb; px++) {
                    int c = px - gx;
                    uint8_t a = (c & 1) ? (row[c >> 1] & 0x0F) : (row[c >> 1] >> 4);
                    if (!a) continue;
                    d[px] = (a == 15) ? g->c1 : gfx_mix(d[px], g->c1, (uint8_t)(a * 17));
                }
            }
        }
        return;
    }

    int r = g->r;
    for (int py = y0; py < y1; py++) {
        uint16_t *d = s->p + (py - s->y0) * s->w - s->x0;
        uint16_t col = g->c1;
        if (g->type == GI_GRAD && g->h > 1) col = gfx_mix(g->c1, g->c2, (uint8_t)((py - g->y) * 255 / (g->h - 1)));
        bool corner_row = (py < g->y + r) || (py >= g->y + g->h - r);
        int t = g->t;
        bool inner_row = py >= g->y + t && py < g->y + g->h - t;
        for (int px = x0; px < x1; px++) {
            uint8_t a;
            if (g->type == GI_FRAME) {
                bool edge = !inner_row || px < g->x + t || px >= g->x + g->w - t;
                if (!corner_row && !edge) { px = g->x + g->w - t - 1; continue; }
                int o = rr_cov(px, py, g->x, g->y, g->w, g->h, r);
                int i = rr_cov(px, py, g->x + t, g->y + t, g->w - 2 * t, g->h - 2 * t, r > t ? r - t : 0);
                a = (uint8_t)(o > i ? o - i : 0);
            } else if (corner_row && (px < g->x + r || px >= g->x + g->w - r)) {
                a = rr_cov(px, py, g->x, g->y, g->w, g->h, r);
            } else a = 255;
            if (a == 255) d[px] = col;
            else if (a) d[px] = gfx_mix(d[px], col, a);
        }
    }
}

static void render_rect(rect_t R)
{
    for (int y = R.y0; y < R.y1; y += SH) {
        strip_t s = { R.x0, y, R.x1, y + SH < R.y1 ? y + SH : R.y1, R.x1 - R.x0, sbuf[sb] };
        int n = s.w * (s.y1 - s.y0);
        for (int i = 0; i < n; i++) s.p[i] = 0;
        for (int i = 0; i < n_it; i++) {
            const gitem_t *g = &it[i];
            if (g->bx1 <= s.x0 || g->bx0 >= s.x1 || g->by1 <= s.y0 || g->by0 >= s.y1) continue;
            draw_item(g, &s);
        }
        hw_lcd_window((uint16_t)s.x0, (uint16_t)s.y0, (uint16_t)(s.x1 - 1), (uint16_t)(s.y1 - 1));
        hw_lcd_dma(s.p, (uint32_t)n);
        sb ^= 1;
    }
}

static void add_dirty(int x0, int y0, int x1, int y1)
{
    if (x0 >= x1 || y0 >= y1) return;
    rect_t r = { (int16_t)x0, (int16_t)y0, (int16_t)x1, (int16_t)y1 };
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < n_dirty; i++) {
            rect_t *d = &dirty[i];
            if (r.x0 <= d->x1 + 4 && r.x1 >= d->x0 - 4 && r.y0 <= d->y1 + 4 && r.y1 >= d->y0 - 4) {
                if (r.x0 > d->x0) r.x0 = d->x0;
                if (r.y0 > d->y0) r.y0 = d->y0;
                if (r.x1 < d->x1) r.x1 = d->x1;
                if (r.y1 < d->y1) r.y1 = d->y1;
                dirty[i] = dirty[--n_dirty];
                i = -1;
            }
        }
    }
    if (n_dirty < MAX_DIRTY) dirty[n_dirty++] = r;
    else full = true;
}

void gfx_end(void)
{
    n_dirty = 0;
    if (!full) {
        int n = n_it > n_prev ? n_it : n_prev;
        for (int i = 0; i < n; i++) {
            bool hn = i < n_it, hp = i < n_prev;
            if (hn && hp && it[i].hash == prev[i].hash) continue;
            if (hp) add_dirty(prev[i].x0, prev[i].y0, prev[i].x1, prev[i].y1);
            if (hn) add_dirty(it[i].bx0, it[i].by0, it[i].bx1, it[i].by1);
            if (full) break;
        }
    }
    if (full) { n_dirty = 1; dirty[0] = (rect_t){ 0, 0, LCD_W, LCD_H }; full = false; }
    for (int i = 0; i < n_dirty; i++) render_rect(dirty[i]);
    hw_lcd_wait();
    for (int i = 0; i < n_it; i++)
        prev[i] = (gsig_t){ it[i].bx0, it[i].by0, it[i].bx1, it[i].by1, it[i].hash };
    n_prev = n_it;
}
