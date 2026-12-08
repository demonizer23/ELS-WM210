#include <string.h>
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include "ui_int.h"
#include "lcd.h"
#include "hw.h"
#include "inputs.h"
#include "config.h"
#include "app.h"
#include "spindle.h"
#include "motion.h"
#include "ops.h"
#include "gcode.h"
#include "usbdisk.h"

#define FRAME_MS   33
#define MAX_HITS   80
#define DRAG_TH    12

typedef struct { int16_t x, y, w, h; uint16_t id; } hit_t;

static hit_t    hits[MAX_HITS], phits[MAX_HITS];
static int      nh, nph;
static uint16_t idc;
static bool     t_down, t_was, t_drag, t_rel, no_hits;
static int      t_x, t_y, p_x, p_y;
static uint16_t press_id, click_id;
static uint32_t joy_evt;
static scr_t    scr = SCR_MAIN, scr_prev_frame = (scr_t)255, kp_ret;
static bool     entered;
static char     msg_text[160];
uint32_t        ui_now;
scr_t           ui_back_to = SCR_MAIN;
bool            ui_mat_picked;

/* ---------------- ядро ---------------- */
uint16_t ui_id(void) { return ++idc; }

static uint16_t hit_at(const hit_t *h, int n, int x, int y)
{
    for (int i = n - 1; i >= 0; i--)
        if (x >= h[i].x && x < h[i].x + h[i].w && y >= h[i].y && y < h[i].y + h[i].h) return h[i].id;
    return 0;
}

bool ui_hit(uint16_t id, int x, int y, int w, int h)
{
    if (no_hits) return false;
    if (nh < MAX_HITS) hits[nh++] = (hit_t){ (int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, id };
    return click_id == id;
}

bool ui_down(uint16_t id)  { return !no_hits && t_down && !t_drag && press_id == id; }
bool ui_touching(void)     { return t_down; }
int  ui_touch_y(void)      { return t_y; }
int  ui_drag_dy(void)      { return t_drag ? t_y - p_y : 0; }
bool ui_dragging(void)     { return t_drag; }
bool ui_entered(void)      { return entered; }
uint32_t ui_joy_events(void) { uint32_t e = joy_evt; joy_evt = 0; return e; }

bool ui_released_at(int *x, int *y)
{
    if (!t_rel || t_drag || no_hits) return false;
    *x = t_x; *y = t_y;
    return true;
}

void  ui_goto(scr_t s) { scr = s; }
scr_t ui_screen(void)  { return scr; }
void  ui_message(const char *t) { strncpy(msg_text, t, sizeof msg_text - 1); }

static void touch_update(void)
{
    int x, y;
    bool d = touch_get(&x, &y);
    t_rel = false;
    click_id = 0;
    if (d) {
        t_x = x; t_y = y;
        if (!t_was) { p_x = x; p_y = y; t_drag = false; press_id = hit_at(phits, nph, x, y); }
        else if (!t_drag && (abs(y - p_y) > DRAG_TH || abs(x - p_x) > DRAG_TH)) t_drag = true;
    } else if (t_was) {
        t_rel = true;
        if (!t_drag && hit_at(phits, nph, t_x, t_y) == press_id) click_id = press_id;
    }
    t_down = d;
    t_was = d;
}

/* ---------------- виджеты ---------------- */
static void style_cols(int st, uint16_t *a, uint16_t *b, uint16_t *tc)
{
    *tc = C_TEXT;
    switch (st) {
    case ST_ACC:   *a = C_ACC;   *b = C_ACC_D;   break;
    case ST_GREEN: *a = C_GREEN; *b = C_GREEN_D; break;
    case ST_RED:   *a = C_RED;   *b = C_RED_D;   break;
    case ST_BLUE:
    case ST_SEL:   *a = C_BLUE;  *b = C_BLUE_D;  break;
    case ST_TEAL:  *a = C_TEAL;  *b = C_TEAL_D;  break;
    case ST_GHOST: *a = C_BG;    *b = C_BG;      *tc = C_DIM; break;
    default:       *a = C_PANEL2; *b = C_PANEL;  break;
    }
}

bool btn2(int x, int y, int w, int h, const char *label, const char *sub, int st)
{
    uint16_t id = ui_id();
    bool clk = ui_hit(id, x, y, w, h);
    uint16_t a, b, tc;
    style_cols(st, &a, &b, &tc);
    if (ui_down(id)) { a = gfx_mix(a, 0, 90); b = gfx_mix(b, 0, 90); }
    int r = h > 40 ? 10 : 8;
    if (st == ST_GHOST) gfx_frame(x, y, w, h, C_LINE, r, 2);
    else {
        gfx_grad(x, y, w, h, a, b, r);
        if (st == ST_NORM) gfx_frame(x, y, w, h, C_LINE, r, 1);
    }
    const font_t *f = h >= 48 ? &font_m : (h >= 34 ? &font_m : &font_s);
    if (sub) {
        if (h < 50) f = &font_s;
        gfx_text(x + 4, y + 4, w - 8, h / 2, f, tc, AL_C, label);
        gfx_text(x + 4, y + h / 2 - 2, w - 8, h / 2, &font_s, st == ST_NORM ? C_DIM : C_TEXT, AL_C, sub);
    } else gfx_text(x + 4, y, w - 8, h, f, tc, AL_C, label);
    return clk;
}

bool btn(int x, int y, int w, int h, const char *label, int st) { return btn2(x, y, w, h, label, 0, st); }

void panel(int x, int y, int w, int h)
{
    gfx_fill(x, y, w, h, C_PANEL, 12);
    gfx_frame(x, y, w, h, C_LINE, 12, 1);
}

void pill_rpm(int x, int y)
{
    char b[24];
    bool run = sp_running();
    float r = fabsf(sp_rpm());
    gfx_fill(x, y, 162, 30, run ? C_GREEN_D : C_PANEL2, 15);
    /* точка: жёлтая — обороты от ручки, оранжевая — из каталога */
    gfx_fill(x + 9, y + 9, 12, 12, sp_is_knob() ? C_YEL : C_ACC, 6);
    if (!run) gfx_fill(x + 12, y + 12, 6, 6, C_PANEL2, 3);
    gfx_textf(x + 24, y, 76, 30, &font_m, C_TEXT, AL_R, "%d", (int)(r + 0.5f));
    snprintf(b, sizeof b, "об/мин");
    gfx_text(x + 104, y, 56, 30, &font_s, C_DIM, AL_L, b);
}

bool header(const char *title, bool back)
{
    bool r = false;
    gfx_fill(0, 0, LCD_W, 40, C_PANEL, 0);
    gfx_fill(0, 40, LCD_W, 1, C_LINE, 0);
    int tx = 12;
    if (back) {
        r = btn(4, 4, 52, 32, "←", ST_NORM);
        tx = 64;
    }
    gfx_text(tx, 0, 250, 40, &font_m, C_TEXT, AL_L, title);
    if (usb_mounted()) {
        if (btn(LCD_W - 228, 6, 56, 28, "USB", ST_BLUE) && scr != SCR_CNC) ui_goto(SCR_CNC);
    }
    pill_rpm(LCD_W - 166, 5);
    return r;
}

bool field(int x, int y, int w, int h, const char *label, const char *value)
{
    uint16_t id = ui_id();
    bool clk = ui_hit(id, x, y, w, h);
    uint16_t bg = ui_down(id) ? C_LINE : C_PANEL2;
    gfx_fill(x, y, w, h, bg, 8);
    gfx_text(x + 10, y, w / 2, h, &font_s, C_DIM, AL_L, label);
    gfx_text(x + w / 2 - 10, y, w / 2, h, &font_m, C_TEXT, AL_R, value);
    return clk;
}

/* ---------------- клавиатура ---------------- */
static float   *kp_ptr;
static const void *kp_done;
static char     kp_title[48], kp_buf[16];
static float    kp_min, kp_max;
static int      kp_dec;

void ui_edit(float *v, const char *title, float min, float max, int dec)
{
    kp_ptr = v;
    kp_min = min; kp_max = max; kp_dec = dec;
    strncpy(kp_title, title, sizeof kp_title - 1);
    kp_buf[0] = 0;
    kp_ret = scr;
    scr = SCR_KEYPAD;
}

bool ui_edited(const void *p)
{
    if (kp_done && kp_done == p) { kp_done = 0; return true; }
    return false;
}

void scr_keypad(void)
{
    char b[40], t1[12], t2[12];
    gfx_fill(0, 0, LCD_W, LCD_H, C_BG, 0);
    gfx_fill(0, 0, LCD_W, 40, C_PANEL, 0);
    gfx_text(12, 0, LCD_W - 24, 40, &font_m, C_TEXT, AL_L, kp_title);
    gfx_fill(8, 48, 300, 56, C_PANEL2, 10);
    gfx_text(16, 48, 284, 56, &font_l, kp_buf[0] ? C_TEXT : C_DIM, AL_R, kp_buf[0] ? kp_buf : ftoa_s(t1, *kp_ptr, kp_dec));
    snprintf(b, sizeof b, "от %s до %s", ftoa_s(t1, kp_min, kp_dec), ftoa_s(t2, kp_max, kp_dec));
    gfx_text(316, 48, 156, 56, &font_s, C_DIM, AL_C, b);

    static const char *keys[12] = { "7", "8", "9", "4", "5", "6", "1", "2", "3", "±", "0", "." };
    for (int i = 0; i < 12; i++) {
        int cx = 8 + (i % 3) * 102, cy = 112 + (i / 3) * 52;
        if (btn(cx, cy, 96, 46, keys[i], ST_NORM)) {
            int n = (int)strlen(kp_buf);
            if (i == 9) {
                if (kp_buf[0] == '-') memmove(kp_buf, kp_buf + 1, (size_t)n);
                else if (n < 14) { memmove(kp_buf + 1, kp_buf, (size_t)n + 1); kp_buf[0] = '-'; }
            } else if (i == 11) {
                if (kp_dec && !strchr(kp_buf, '.') && n < 14) { kp_buf[n] = '.'; kp_buf[n + 1] = 0; }
            } else if (n < 12) { kp_buf[n] = keys[i][0]; kp_buf[n + 1] = 0; }
        }
    }
    if (btn(316, 112, 156, 46, "⌫", ST_NORM)) { int n = (int)strlen(kp_buf); if (n) kp_buf[n - 1] = 0; }
    if (btn(316, 164, 156, 46, "Отмена", ST_NORM)) scr = kp_ret;
    if (btn(316, 216, 156, 98, "OK", ST_ACC)) {
        if (kp_buf[0]) {
            bool ok;
            float v = atof_s(kp_buf, &ok);
            if (ok) {
                if (v < kp_min) v = kp_min;
                if (v > kp_max) v = kp_max;
                *kp_ptr = v;
                kp_done = kp_ptr;
            }
        }
        scr = kp_ret;
    }
}

/* ---------------- главный экран ---------------- */
static void tile_colors(uint8_t type, uint16_t *a, uint16_t *b)
{
    switch (type) {
    case OPT_TURN:   *a = RGB(250, 140, 30); *b = RGB(190, 70, 10); break;
    case OPT_THREAD: *a = RGB(50, 150, 235); *b = RGB(25, 80, 165); break;
    case OPT_PASS:   *a = RGB(20, 180, 160); *b = RGB(5, 100, 100); break;
    default:         *a = C_PURP; *b = C_PURP_D; break;
    }
}

/* помещается ли текст в maxl строк ширины w (слова не режутся) */
static bool wrap_fits(const font_t *f, const char *s, int w, int maxl)
{
    char word[64];
    int lines = 1, lw = 0, sp = gfx_text_w(f, " ");
    while (*s) {
        int n = 0;
        while (s[n] && s[n] != ' ' && n < 62) n++;
        memcpy(word, s, (size_t)n); word[n] = 0;
        int ww = gfx_text_w(f, word);
        if (ww > w) return false;
        if (lw && lw + sp + ww > w) { lines++; lw = ww; } else lw += (lw ? sp : 0) + ww;
        s += n;
        while (*s == ' ') s++;
    }
    return lines <= maxl;
}

/* перенос по словам, до maxl строк */
static void text_wrap(int x, int y, int w, const font_t *f, uint16_t c, const char *s, int maxl)
{
    char line[64];
    for (int ln = 0; *s && ln < maxl; ln++) {
        int cut = 0, k = 0;
        for (;;) {
            int e = k;
            while (s[e] && s[e] != ' ') e++;
            if (e > 62) e = 62;
            memcpy(line, s, (size_t)e); line[e] = 0;
            if (cut > 0 && gfx_text_w(f, line) > w) break;
            cut = e;
            if (!s[e] || e >= 62) break;
            k = e + 1;
        }
        if (ln == maxl - 1) { cut = (int)strlen(s); if (cut > 62) cut = 62; }
        memcpy(line, s, (size_t)cut); line[cut] = 0;
        gfx_text(x, y + ln * f->height, w, f->height, f, c, AL_L | AL_T, line);
        s += cut;
        while (*s == ' ') s++;
    }
}

void op_subtitle(const op_t *o, char *b, int n)
{
    char t[12];
    const char *mn = (o->mat >= 0 && o->mat < g_cfg.nmat) ? g_cfg.mat[o->mat].name : "";
    switch (o->type) {
    case OPT_TURN:
        snprintf(b, (size_t)n, "%s · %s мм/об", g_cfg.mat[g_rt.mat].name, ftoa_s(t, g_rt.feed, 2));
        break;
    case OPT_THREAD:
        if (o->ask_pitch) snprintf(b, (size_t)n, o->inch ? "Шаг из таблицы TPI" : "Шаг из таблицы");
        else if (o->inch) snprintf(b, (size_t)n, "%s ниток/дюйм", ftoa_s(t, o->pitch / 100.0f, 0));
        else snprintf(b, (size_t)n, "Шаг %s мм", ftoa_s(t, o->pitch / 1000.0f, 2));
        break;
    default:
        snprintf(b, (size_t)n, "%s%s%s", mn, *mn ? " · ось " : "ось ", o->axis == AX_X ? "X" : "Z");
        break;
    }
}

void scr_main(void)
{
    char b[64];
    g_ui_jog = true;
    gfx_fill(0, 0, LCD_W, LCD_H, C_BG, 0);
    gfx_fill(0, 0, LCD_W, 40, C_PANEL, 0);
    gfx_fill(0, 40, LCD_W, 1, C_LINE, 0);
    if (btn(4, 4, 44, 32, "⚙", ST_NORM)) ui_goto(SCR_SETTINGS);
    gfx_text(56, 0, 120, 40, &font_m, C_TEXT, AL_L, "ELS WM210");
    char z[16];
    gfx_textf(160, 0, 100, 40, &font_m, C_ACC, AL_R, "Z %s", ftoa_s(z, mot_work(AX_Z), 2));
    if (usb_mounted() && btn(LCD_W - 228, 6, 56, 28, "USB", ST_BLUE)) ui_goto(SCR_CNC);
    pill_rpm(LCD_W - 166, 5);

    /* 4 самых частых операции */
    int top[4] = { -1, -1, -1, -1 };
    for (int k = 0; k < 4; k++) {
        int best = -1;
        for (int i = 0; i < g_cfg.nop; i++) {
            bool used = false;
            for (int j = 0; j < k; j++) if (top[j] == i) used = true;
            if (used) continue;
            if (best < 0 || g_cfg.op[i].usage > g_cfg.op[best].usage) best = i;
        }
        top[k] = best;
    }
    for (int k = 0; k < 4; k++) {
        int x = 8 + (k & 1) * 236, y = 48 + (k >> 1) * 104;
        if (top[k] < 0) continue;
        const op_t *o = &g_cfg.op[top[k]];
        uint16_t id = ui_id();
        bool clk = ui_hit(id, x, y, 228, 98);
        uint16_t a, c;
        tile_colors(o->type, &a, &c);
        if (ui_down(id)) { a = gfx_mix(a, 0, 80); c = gfx_mix(c, 0, 80); }
        gfx_grad(x, y, 228, 98, a, c, 14);
        static const char *ic[] = { "⌀", "↻", "⇄" };
        gfx_text(x + 192, y + 8, 28, 30, &font_l, gfx_mix(a, C_TEXT, 120), AL_R | AL_T, ic[o->type < 3 ? o->type : 0]);
        text_wrap(x + 14, y + 10, 176, wrap_fits(&font_l, o->name, 176, 2) ? &font_l : &font_m, C_TEXT, o->name, 2);
        op_subtitle(o, b, sizeof b);
        gfx_text(x + 14, y + 70, 204, 20, &font_s, gfx_mix(c, C_TEXT, 210), AL_L, b);
        if (clk) ui_open_op(top[k]);
    }
    snprintf(b, sizeof b, "%s", g_cfg.mat[g_rt.mat].name);
    if (btn2(8, 258, 228, 56, "Материалы", b, ST_NORM)) { ui_back_to = SCR_MAIN; ui_goto(SCR_MATS); }
    snprintf(b, sizeof b, "резьбы, проточки, %d шт.", g_cfg.nop);
    if (btn2(244, 258, 228, 56, "Операции", b, ST_NORM)) ui_goto(SCR_OPS);

    if (ui_joy_events() & IN_JB) sp_knob(!sp_is_knob());
}

/* ---------------- списки ---------------- */
typedef void (*row_fn)(int i, int x, int y, int w, int h, bool sel);

static int list(int x, int y, int w, int h, int n, int rh, int *scroll, int sel, row_fn fn)
{
    static int sc0;
    static bool drag_active;
    uint16_t id = ui_id();
    ui_hit(id, x, y, w, h);
    int maxs = n * rh - h;
    if (maxs < 0) maxs = 0;
    if (ui_dragging() && !drag_active && ui_touching()) { drag_active = true; sc0 = *scroll; }
    if (drag_active) {
        if (!ui_touching()) drag_active = false;
        else *scroll = sc0 - ui_drag_dy();
    }
    if (*scroll < 0) *scroll = 0;
    if (*scroll > maxs) *scroll = maxs;

    gfx_clip(x, y, w, h);
    int first = *scroll / rh;
    for (int i = first; i < n && (i * rh - *scroll) < h; i++) {
        int ry = y + i * rh - *scroll;
        fn(i, x, ry, w, rh, i == sel);
    }
    gfx_noclip();
    if (maxs > 0) {  /* полоса прокрутки */
        int bh = h * h / (n * rh);
        if (bh < 20) bh = 20;
        int by = y + (h - bh) * *scroll / maxs;
        gfx_fill(x + w - 4, by, 3, bh, C_LINE, 1);
    }
    int tx, ty;
    if (ui_released_at(&tx, &ty) && tx >= x && tx < x + w && ty >= y && ty < y + h) {
        int i = (ty - y + *scroll) / rh;
        if (i >= 0 && i < n) return i;
    }
    return -1;
}

static void row_mat(int i, int x, int y, int w, int h, bool sel)
{
    const material_t *m = &g_cfg.mat[i];
    char b[48], t1[10], t2[10];
    gfx_fill(x + 4, y + 3, w - 12, h - 6, sel ? C_BLUE_D : C_PANEL, 10);
    gfx_fill(x + 14, y + h / 2 - 5, 10, 10, sel ? C_ACC : C_LINE, 5);
    gfx_text(x + 34, y + 4, w - 200, h / 2 + 2, &font_m, C_TEXT, AL_L, m->name);
    float rpm = m->vc ? rpm_from_vc(m->vc, g_rt.dia) : m->rpm;
    if (m->vc) snprintf(b, sizeof b, "Vc %d м/мин", m->vc);
    else snprintf(b, sizeof b, "фикс. обороты");
    gfx_text(x + 34, y + h / 2, w - 200, h / 2 - 4, &font_s, C_DIM, AL_L, b);
    if (rpm > CFG.rpm_max) rpm = CFG.rpm_max;
    if (rpm < CFG.rpm_min) rpm = CFG.rpm_min;
    gfx_textf(x + w - 170, y + 4, 150, h / 2 + 2, &font_m, C_ACC, AL_R, "%d об/мин", (int)rpm);
    snprintf(b, sizeof b, "S %s / %s мм/об", ftoa_s(t1, m->f_rough / 1000.0f, 2), ftoa_s(t2, m->f_fin / 1000.0f, 3));
    gfx_text(x + w - 230, y + h / 2, 210, h / 2 - 4, &font_s, C_DIM, AL_R, b);
}

void scr_mats(void)
{
    static int scroll;
    char b[48], t[10];
    gfx_fill(0, 0, LCD_W, LCD_H, C_BG, 0);
    snprintf(b, sizeof b, "Материалы  Ø%s", ftoa_s(t, g_rt.dia, 0));
    if (header(b, true)) ui_goto(ui_back_to);
    int i = list(0, 44, LCD_W, LCD_H - 44, g_cfg.nmat, 58, &scroll, g_rt.mat, row_mat);
    if (i >= 0) {
        app_apply_material(i, true);
        if (ui_back_to == SCR_MAIN) {         /* с главного: сразу к точению */
            for (int k = 0; k < g_cfg.nop; k++) if (g_cfg.op[k].type == OPT_TURN) { ui_open_op(k); return; }
        }
        if ((ui_back_to == SCR_PASS || ui_back_to == SCR_THREAD) && g_rt.op >= 0) {
            g_cfg.op[g_rt.op].mat = (int8_t)i;
            ui_mat_picked = true;
            cfg_save_later();
        }
        ui_goto(ui_back_to);
    }
}

static void row_op(int i, int x, int y, int w, int h, bool sel)
{
    const op_t *o = &g_cfg.op[i];
    char b[64];
    uint16_t a, c;
    tile_colors(o->type, &a, &c);
    gfx_fill(x + 4, y + 3, w - 12, h - 6, sel ? C_PANEL2 : C_PANEL, 10);
    gfx_fill(x + 4, y + 3, 8, h - 6, a, 4);
    gfx_text(x + 22, y + 4, w - 60, h / 2 + 2, &font_m, C_TEXT, AL_L, o->name);
    op_subtitle(o, b, sizeof b);
    gfx_text(x + 22, y + h / 2, w - 60, h / 2 - 4, &font_s, C_DIM, AL_L, b);
    gfx_text(x + w - 44, y, 30, h, &font_m, C_DIM, AL_C, "›");
}

void scr_ops(void)
{
    static int scroll;
    gfx_fill(0, 0, LCD_W, LCD_H, C_BG, 0);
    if (header("Операции", true)) ui_goto(SCR_MAIN);
    int i = list(0, 44, LCD_W, LCD_H - 44, g_cfg.nop, 58, &scroll, g_rt.op, row_op);
    if (i >= 0) ui_open_op(i);
}

/* ---------------- настройки ---------------- */
static float set_val;
static int   set_idx = -1;
static bool  set_dirty;

static void row_param(int i, int x, int y, int w, int h, bool sel)
{
    (void)sel;
    char t[16];
    const param_desc_t *p = &g_params[i];
    gfx_fill(x + 4, y + 2, w - 12, h - 4, C_PANEL, 8);
    gfx_text(x + 16, y, w - 150, h, &font_s, C_TEXT, AL_L, p->label);
    float v = param_get(p);
    if (p->type == PT_BOOL) {
        gfx_fill(x + w - 76, y + h / 2 - 12, 52, 24, v > 0.5f ? C_GREEN : C_LINE, 12);
        gfx_fill(v > 0.5f ? x + w - 48 : x + w - 72, y + h / 2 - 8, 16, 16, C_TEXT, 8);
    } else
        gfx_text(x + w - 150, y, 130, h, &font_m, C_ACC, AL_R, ftoa_s(t, v, p->dec));
}

void scr_settings(void)
{
    static int scroll;
    g_ui_jog = false;
    gfx_fill(0, 0, LCD_W, LCD_H, C_BG, 0);
    if (header("Настройки", true)) {
        if (set_dirty) { cfg_save(); mot_init(); lcd_init(); gfx_invalidate(); set_dirty = false; }
        ui_goto(SCR_MAIN);
        return;
    }
    if (set_idx >= 0 && ui_edited(&set_val)) {
        param_set(&g_params[set_idx], set_val);
        set_dirty = true;
    }
    int i = list(0, 44, LCD_W, LCD_H - 44 - 50, g_nparams, 44, &scroll, -1, row_param);
    if (i >= 0) {
        const param_desc_t *p = &g_params[i];
        if (p->type == PT_BOOL) { param_set(p, param_get(p) > 0.5f ? 0 : 1); set_dirty = true; }
        else { set_idx = i; set_val = param_get(p); ui_edit(&set_val, p->label, p->min, p->max, p->dec); }
    }
    char b[40];
    snprintf(b, sizeof b, "Версия %s", FW_VERSION_STR);
    gfx_text(12, LCD_H - 46, 140, 44, &font_s, C_DIM, AL_L, b);
    if (btn(160, LCD_H - 46, 150, 40, "Заводские", ST_NORM)) { cfg_defaults_settings(); set_dirty = true; }
    if (btn(320, LCD_H - 46, 152, 40, "Сохранить", ST_ACC)) {
        cfg_save(); mot_init(); lcd_init(); gfx_invalidate(); set_dirty = false;
        ui_message("Настройки сохранены");
    }
}

/* ---------------- служебное ---------------- */
static void draw_modal(void)
{
    gfx_fill(50, 70, 380, 180, C_PANEL2, 16);
    gfx_frame(50, 70, 380, 180, C_ACC, 16, 2);
    text_wrap(70, 84, 340, &font_m, C_TEXT, msg_text, 4);
    no_hits = false;    /* касания принимает только окно */
    if (btn(170, 198, 140, 42, "OK", ST_ACC) || (ui_joy_events() & IN_JB)) msg_text[0] = 0;
}

void ui_progress(const char *title, const char *text, int pct)
{
    gfx_begin();
    gfx_fill(0, 0, LCD_W, LCD_H, C_BG, 0);
    gfx_text(0, 70, LCD_W, 40, &font_l, C_ACC, AL_C, title);
    gfx_text(20, 120, LCD_W - 40, 30, &font_m, C_TEXT, AL_C, text);
    if (pct >= 0) {
        gfx_fill(40, 180, 400, 24, C_PANEL2, 12);
        gfx_fill(40, 180, 400 * (pct > 100 ? 100 : pct) / 100, 24, C_ACC, 12);
        gfx_textf(0, 210, LCD_W, 30, &font_m, C_DIM, AL_C, "%d %%", pct);
    }
    gfx_end();
}

void ui_init(void)
{
    scr = SCR_MAIN;
}

void ui_poll(void)
{
    static uint32_t last;
    uint32_t now = hw_ms();
    if (now - last < FRAME_MS) return;
    last = now;
    ui_now = now;
    touch_update();
    joy_evt |= in_take_ui(IN_JB);

    entered = scr != scr_prev_frame;
    if (entered) { press_id = 0; click_id = 0; }
    scr_prev_frame = scr;

    memcpy(phits, hits, sizeof(hit_t) * (size_t)nh);
    nph = nh;
    nh = 0;
    idc = 0;
    no_hits = msg_text[0] != 0;
    g_ui_ops = false;
    gfx_begin();
    scr_t cur = scr;
    switch (cur) {
    case SCR_MAIN:     scr_main(); break;
    case SCR_MATS:     g_ui_jog = false; scr_mats(); break;
    case SCR_OPS:      g_ui_jog = false; scr_ops(); break;
    case SCR_TURN:     scr_turn(); break;
    case SCR_PASS:     scr_pass(); break;
    case SCR_THREAD:   scr_thread(); break;
    case SCR_PITCH:    g_ui_jog = false; scr_pitch(); break;
    case SCR_CNC:      g_ui_jog = false; scr_cnc(); break;
    case SCR_SETTINGS: scr_settings(); break;
    case SCR_KEYPAD:   g_ui_jog = false; scr_keypad(); break;
    }
    if (msg_text[0]) draw_modal();
    gfx_end();
}
