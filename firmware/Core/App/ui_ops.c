/* Экраны операций: точение, проходы (коллектор/лобовины), резьба, выбор шага, ЧПУ */
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "ui_int.h"
#include "config.h"
#include "app.h"
#include "hw.h"
#include "spindle.h"
#include "motion.h"
#include "ops.h"
#include "gcode.h"
#include "usbdisk.h"

void op_subtitle(const op_t *o, char *b, int n);

static ops_job_t job;
static float f_start, f_end, f_feed, f_rpm, f_infeed, f_depth, f_starts;
static float th_pitch = 1.5f;     /* мм */
static float th_tpi;              /* >0 — дюймовая */
static float f_dia, f_xd;

static op_t *cur_op(void) { return (g_rt.op >= 0 && g_rt.op < g_cfg.nop) ? &g_cfg.op[g_rt.op] : 0; }

static float mat_rpm(int mi)
{
    if (mi < 0 || mi >= g_cfg.nmat) return 300;
    const material_t *m = &g_cfg.mat[mi];
    return m->vc ? rpm_from_vc(m->vc, g_rt.dia) : m->rpm;
}

static void job_sync(void)
{
    op_t *o = cur_op();
    job.start = mot_work_to_mach(job.axis, f_start);
    job.end = mot_work_to_mach(job.axis, f_end);
    job.feed = f_feed;
    job.pitch = th_tpi > 0 ? 25.4f / th_tpi : th_pitch;
    job.starts = (uint8_t)(f_starts < 1 ? 1 : f_starts);
    if (job.start_idx >= job.starts) job.start_idx = 0;
    job.infeed = f_infeed;
    job.depth = f_depth;
    ops_update(&job);
    if (o) {
        o->p_start = f_start; o->p_end = f_end;
        if (o->type == OPT_PASS) o->feed = (uint16_t)(f_feed * 1000.0f + 0.5f);
        o->rpm = (uint16_t)f_rpm;
        o->starts = job.starts;
        o->infeed = (uint16_t)(f_infeed * 1000.0f + 0.5f);
        o->depth = (uint16_t)(f_depth * 1000.0f + 0.5f);
        if (o->type == OPT_THREAD && !o->ask_pitch) {
            o->inch = th_tpi > 0;
            o->pitch = (uint16_t)(th_tpi > 0 ? th_tpi * 100.0f + 0.5f : th_pitch * 1000.0f + 0.5f);
        }
        cfg_save_later();
    }
}

void ui_open_op(int idx)
{
    if (idx < 0 || idx >= g_cfg.nop) return;
    op_t *o = &g_cfg.op[idx];
    if (o->usage < 60000) o->usage++;
    cfg_save_later();
    g_rt.op = (int8_t)idx;
    memset(&job, 0, sizeof job);
    job.type = o->type;
    job.axis = (o->axis == AX_X && CFG.x_enabled) ? AX_X : AX_Z;
    job.xret = 0.5f;
    f_start = o->p_start; f_end = o->p_end;
    f_infeed = o->infeed / 1000.0f;
    f_depth = o->depth / 1000.0f;
    f_starts = o->starts ? o->starts : 1;

    switch (o->type) {
    case OPT_TURN:
        app_apply_material(g_rt.mat, true);
        ui_goto(SCR_TURN);
        return;
    case OPT_PASS: {
        int mi = o->mat >= 0 ? o->mat : g_rt.mat;
        f_rpm = o->rpm ? o->rpm : mat_rpm(mi);
        f_feed = o->feed ? o->feed / 1000.0f : (mi >= 0 ? g_cfg.mat[mi].f_fin / 1000.0f : 0.05f);
        sp_set_rpm(f_rpm);
        f_rpm = sp_target();
        job.auto_return = true;
        ops_begin(&job);
        job_sync();
        ui_goto(SCR_PASS);
        return;
    }
    case OPT_THREAD:
        if (o->inch) { th_tpi = o->pitch / 100.0f; } else { th_tpi = 0; th_pitch = o->pitch / 1000.0f; }
        f_rpm = o->rpm ? o->rpm : CFG.thread_rpm;
        job.auto_return = CFG.x_enabled && job.axis == AX_Z && f_infeed > 0;
        ops_begin(&job);
        {
            float mx = thread_max_rpm(th_tpi > 0 ? 25.4f / th_tpi : th_pitch);
            if (f_rpm > mx) f_rpm = mx;
        }
        sp_set_rpm(f_rpm);
        job_sync();
        if (o->ask_pitch) { ui_back_to = SCR_THREAD; ui_goto(SCR_PITCH); }
        else ui_goto(SCR_THREAD);
        return;
    }
}

/* ---------- общие куски ---------- */
static void dro_big(int x, int y, int w, uint8_t ax, const font_t *f)
{
    char t[16];
    gfx_text(x, y, 30, f->height, &font_l, C_DIM, AL_L, ax == AX_Z ? "Z" : (CFG.x_diam ? "Ø" : "X"));
    gfx_text(x + 30, y, w - 30, f->height, f, C_TEXT, AL_R, ftoa_s(t, mot_work(ax), f == &font_xl ? 2 : 3));
}

/* разбить строку на две по ширине */
static void wrap2(const char *s, const font_t *f, int w, char *l1, char *l2)
{
    int n = (int)strlen(s), cut = n;
    if (n > 46) n = cut = 46;
    char t[48];
    memcpy(t, s, (size_t)n); t[n] = 0;
    if (gfx_text_w(f, t) > w) {
        cut = 0;
        for (int i = 1; i < n; i++) if (s[i] == ' ') {
            memcpy(t, s, (size_t)i); t[i] = 0;
            if (gfx_text_w(f, t) <= w) cut = i; else break;
        }
        if (!cut) cut = n;
    }
    memcpy(l1, s, (size_t)cut); l1[cut] = 0;
    const char *r = s + cut;
    while (*r == ' ') r++;
    strncpy(l2, r, 47); l2[47] = 0;
}

static const char *state_text(void)
{
    switch (ops_state()) {
    case OS_IDLE:     return "Готов. Кнопка — проход";
    case OS_APPROACH:
    case OS_TO_START: return "Подход к началу";
    case OS_XIN:      return "Врезание";
    case OS_PASS:     return job.type == OPT_THREAD ? (mot_sync_started(job.axis) ? "Нарезание" : "Ожидание фазы")
                                                    : "Проход";
    case OS_XOUT:     return "Отвод резца";
    case OS_WAIT_RET: return "Отведите резец, кнопка — возврат";
    case OS_RET:
    case OS_RET_BL:   return "Возврат в начало";
    case OS_WAIT:     return "Кнопка — новый проход";
    case OS_ERR:      return ops_error() ? ops_error() : "Ошибка";
    }
    return "";
}

static void status_panel(void)
{
    char b[48];
    panel(316, 48, 156, 266);
    dro_big(326, 56, 136, job.axis, &font_l);
    if (job.axis == AX_Z && CFG.x_enabled) dro_big(326, 84, 136, AX_X, &font_m);
    snprintf(b, sizeof b, "Проход %u", ops_passes());
    gfx_text(326, 112, 136, 26, &font_m, C_ACC, AL_L, b);
    if (job.infeed > 0 && job.axis == AX_Z && CFG.x_enabled) {
        char t[12];
        snprintf(b, sizeof b, "глуб. %s", ftoa_s(t, ops_depth(), 2));
        gfx_text(326, 138, 80, 22, &font_s, C_DIM, AL_L, b);
    }
    if (btn(406, 138, 58, 22, "сброс", ST_GHOST) && !ops_moving()) ops_reset_count();
    bool err = ops_state() == OS_ERR;
    char l1[48], l2[48];
    wrap2(state_text(), &font_s, 140, l1, l2);
    gfx_text(320, 166, 148, 22, &font_s, err ? C_RED : C_TEXT, AL_C, l1);
    gfx_text(320, 188, 148, 22, &font_s, err ? C_RED : C_TEXT, AL_C, l2);

    ostate_t st = ops_state();
    if (st == OS_ERR) { if (btn(324, 236, 140, 70, "OK", ST_ACC)) ops_confirm(); }
    else if (st == OS_WAIT_RET) { if (btn(324, 236, 140, 70, "Возврат", ST_BLUE)) ops_confirm(); }
    else if (ops_moving()) { if (btn(324, 236, 140, 70, "■  Стоп", ST_RED)) ops_abort(); }
    else if (btn(324, 236, 140, 70, "▶  Проход", ST_GREEN)) ops_confirm();
}

static bool row_pos(int y, const char *label, float *v, uint8_t ax)
{
    char t[16], b[40];
    bool ch = false;
    snprintf(b, sizeof b, "%s %s", label, ax == AX_Z ? "Z" : "X");
    if (field(8, y, 214, 40, b, ftoa_s(t, *v, 3)) && !ops_moving()) ui_edit(v, b, -999, 999, 3);
    if (btn(228, y, 80, 40, "Здесь", ST_NORM) && !ops_moving()) { *v = mot_work(ax); ch = true; }
    if (ui_edited(v)) ch = true;
    return ch;
}

static bool row_rpm(int y, float maxr)
{
    char t[16], b[40];
    bool ch = false;
    if (maxr < CFG.rpm_max) snprintf(b, sizeof b, "Об/мин ≤%d", (int)maxr);
    else snprintf(b, sizeof b, "Обороты");
    if (sp_is_knob()) {
        if (field(8, y, 214, 40, b, ftoa_s(t, sp_target(), 0))) ui_edit(&f_rpm, "Обороты", CFG.rpm_min, maxr, 0);
        if (btn(228, y, 80, 40, "Ручка", ST_SEL)) { sp_set_rpm(f_rpm); }
    } else {
        if (field(8, y, 214, 40, b, ftoa_s(t, f_rpm, 0))) ui_edit(&f_rpm, "Обороты", CFG.rpm_min, maxr, 0);
        if (btn(228, y, 80, 40, "Ручка", ST_GHOST)) sp_knob(true);
    }
    if (ui_edited(&f_rpm)) { sp_set_rpm(f_rpm); ch = true; }
    return ch;
}

/* ---------- точение ---------- */
void scr_turn(void)
{
    char b[48], t[16], t2[16];
    g_ui_jog = true;
    gfx_fill(0, 0, LCD_W, LCD_H, C_BG, 0);
    op_t *o = cur_op();
    if (header(o ? o->name : "Точение", true)) { ui_goto(SCR_MAIN); return; }
    if (ui_entered()) f_dia = g_rt.dia;

    snprintf(b, sizeof b, "%s  ▼", g_cfg.mat[g_rt.mat].name);
    if (btn(8, 46, 300, 42, b, ST_NORM)) { ui_back_to = SCR_TURN; ui_goto(SCR_MATS); }
    snprintf(b, sizeof b, "Ø %s мм", ftoa_s(t, g_rt.dia, 1));
    if (btn(316, 46, 156, 42, b, ST_NORM)) ui_edit(&f_dia, "Диаметр заготовки, мм", 1, 300, 1);
    if (ui_edited(&f_dia)) { g_rt.dia = f_dia; if (!sp_is_knob()) app_apply_material(g_rt.mat, true); }

    /* обороты */
    panel(8, 96, 228, 150);
    gfx_text(20, 102, 200, 22, &font_s, C_DIM, AL_L, "ОБОРОТЫ, об/мин");
    gfx_textf(16, 124, 210, 56, &font_xl, sp_running() ? C_TEXT : C_DIM, AL_R, "%d", (int)(fabsf(sp_rpm()) + 0.5f));
    snprintf(b, sizeof b, "задано %d", (int)sp_target());
    gfx_text(20, 182, 110, 22, &font_s, C_DIM, AL_L, b);
    if (sp_is_knob()) { if (btn(132, 182, 96, 28, "Ручка", ST_SEL)) app_apply_material(g_rt.mat, true); }
    else if (btn(132, 182, 96, 28, "Каталог", ST_ACC)) sp_knob(true);
    gfx_text(20, 214, 210, 26, &font_s, C_DIM, AL_L, sp_running() ? "шпиндель вращается" : "шпиндель стоит");

    /* DRO */
    panel(244, 96, 228, 150);
    if (CFG.x_enabled) {
        dro_big(254, 104, 208, AX_Z, &font_l);
        dro_big(254, 140, 208, AX_X, &font_l);
        if (btn(254, 190, 96, 46, "Z = 0", ST_NORM)) mot_set_work(AX_Z, 0);
        if (btn(366, 190, 96, 46, CFG.x_diam ? "Ø = …" : "X = …", ST_NORM)) {
            f_xd = mot_work(AX_X); ui_edit(&f_xd, CFG.x_diam ? "Текущий диаметр, мм" : "Текущий X, мм", -999, 999, 3);
        }
        if (ui_edited(&f_xd)) mot_set_work(AX_X, f_xd);
    } else {
        gfx_text(256, 102, 100, 22, &font_s, C_DIM, AL_L, "ПОЛОЖЕНИЕ Z, мм");
        gfx_text(252, 124, 212, 56, &font_xl, C_TEXT, AL_R, ftoa_s(t, mot_work(AX_Z), 2));
        if (btn(254, 190, 208, 46, "Обнулить Z", ST_NORM)) mot_set_work(AX_Z, 0);
    }

    /* подача */
    panel(8, 254, 464, 60);
    if (btn(16, 262, 56, 44, "−", ST_NORM)) { g_rt.feed -= g_rt.feed > 0.1f ? 0.01f : 0.005f; if (g_rt.feed < 0.005f) g_rt.feed = 0.005f; }
    snprintf(b, sizeof b, "%s мм/об", ftoa_s(t, g_rt.feed, 3));
    gfx_text(78, 256, 180, 34, &font_l, C_ACC, AL_C, b);
    float mmmin = g_rt.feed * fabsf(sp_target());
    snprintf(b, sizeof b, "≈ %s мм/мин · твист %d%%", ftoa_s(t2, mmmin * app_feed_override(), 0),
             (int)(app_feed_override() * 100.0f + 0.5f));
    gfx_text(78, 286, 180, 22, &font_s, C_DIM, AL_C, b);
    if (btn(264, 262, 56, 44, "+", ST_NORM)) { g_rt.feed += g_rt.feed >= 0.1f ? 0.01f : 0.005f; if (g_rt.feed > 2) g_rt.feed = 2; }
    if (btn(330, 262, 134, 44, g_rt.finish ? "Чистовая" : "Черновая", g_rt.finish ? ST_TEAL : ST_ACC)) {
        g_rt.finish = !g_rt.finish;
        app_apply_material(g_rt.mat, false);
    }
    if (ui_joy_events() & IN_JB) {
        if (sp_is_knob()) app_apply_material(g_rt.mat, true); else sp_knob(true);
    }
}

/* ---------- проходы (коллектор, лобовины, торцовка) ---------- */
void scr_pass(void)
{
    char t[16];
    g_ui_ops = true;
    g_ui_jog = !ops_moving();
    gfx_fill(0, 0, LCD_W, LCD_H, C_BG, 0);
    op_t *o = cur_op();
    if (header(o ? o->name : "Проход", true)) { ops_abort(); ui_goto(SCR_MAIN); return; }
    bool ch = false;
    if (ui_mat_picked && o && o->mat >= 0) {      /* новый материал -> его режимы */
        ui_mat_picked = false;
        o->rpm = 0; o->feed = 0;
        f_rpm = mat_rpm(o->mat);
        f_feed = g_cfg.mat[o->mat].f_fin / 1000.0f;
        sp_set_rpm(f_rpm);
        f_rpm = sp_target();
        ch = true;
    }
    ch |= row_pos(48, "Начало", &f_start, job.axis);
    ch |= row_pos(94, "Конец", &f_end, job.axis);
    if (field(8, 140, 300, 40, "Подача, мм/об", ftoa_s(t, f_feed, 3))) ui_edit(&f_feed, "Подача, мм/об", 0.005f, 1, 3);
    if (ui_edited(&f_feed)) ch = true;
    ch |= row_rpm(186, CFG.rpm_max);
    const char *mn = (o && o->mat >= 0) ? g_cfg.mat[o->mat].name : "—";
    if (btn2(8, 232, 146, 40, "Материал", mn, ST_NORM) && !ops_moving()) { ui_back_to = SCR_PASS; ui_goto(SCR_MATS); }
    if (btn2(162, 232, 146, 40, "Возврат", job.auto_return ? "автоматически" : "по кнопке", ST_NORM)) {
        job.auto_return = !job.auto_return; ch = true;
    }
    gfx_textf(8, 280, 300, 34, &font_s, C_DIM, AL_L, "Ось %s · %s", job.axis == AX_Z ? "Z" : "X",
              f_end < f_start ? "к патрону / к центру" : "от патрона / от центра");
    if (ch) job_sync();
    status_panel();
}

/* ---------- резьба ---------- */
void scr_thread(void)
{
    char t[16], b[48];
    g_ui_ops = true;
    g_ui_jog = !ops_moving();
    gfx_fill(0, 0, LCD_W, LCD_H, C_BG, 0);
    op_t *o = cur_op();
    if (header(o ? o->name : "Резьба", true)) { ops_abort(); ui_goto(SCR_MAIN); return; }
    bool ch = false;
    float pitch = th_tpi > 0 ? 25.4f / th_tpi : th_pitch;
    if (th_tpi > 0) snprintf(b, sizeof b, "%s TPI", ftoa_s(t, th_tpi, th_tpi == floorf(th_tpi) ? 0 : 1));
    else snprintf(b, sizeof b, "%s мм", ftoa_s(t, th_pitch, th_pitch * 100 == floorf(th_pitch * 100) ? 2 : 3));
    if (field(8, 48, 214, 40, "Шаг", b) && !ops_moving()) { ui_back_to = SCR_THREAD; ui_goto(SCR_PITCH); }
    snprintf(b, sizeof b, "зах. %u/%u", job.start_idx + 1, job.starts);
    if (btn(228, 48, 80, 40, job.starts > 1 ? b : "1 зах.", ST_NORM) && !ops_moving()) {
        if (job.starts > 1) { job.start_idx = (uint8_t)((job.start_idx + 1) % job.starts); ch = true; }
        else ui_edit(&f_starts, "Число заходов", 1, 8, 0);
    }
    if (ui_edited(&f_starts)) { job.start_idx = 0; ch = true; }
    ch |= row_pos(94, "Начало", &f_start, AX_Z);
    ch |= row_pos(140, "Конец", &f_end, AX_Z);
    float mx = thread_max_rpm(pitch);
    ch |= row_rpm(186, mx);
    bool xauto = CFG.x_enabled && job.axis == AX_Z;
    if (xauto) {
        if (field(8, 232, 146, 40, "Врез.", ftoa_s(t, f_infeed, 2))) ui_edit(&f_infeed, "Врезание за проход (радиус), мм", 0, 2, 3);
        if (field(162, 232, 146, 40, "Глуб.", ftoa_s(t, f_depth, 2))) ui_edit(&f_depth, "Глубина резьбы (радиус), мм", 0, 10, 3);
        if (ui_edited(&f_infeed) || ui_edited(&f_depth)) { job.auto_return = f_infeed > 0; ch = true; }
    } else if (btn2(8, 232, 300, 40, "Возврат", job.auto_return ? "автоматически (резец отводится сам)" : "по кнопке после отвода резца", ST_NORM)) {
        job.auto_return = !job.auto_return; ch = true;
    }
    bool right = (f_end < f_start);
    snprintf(b, sizeof b, "%s резьба · ход %s мм/с", right ? "Правая" : "Левая",
             ftoa_s(t, pitch * fabsf(sp_target()) / 60.0f, 1));
    gfx_text(8, 280, 300, 34, &font_s, C_DIM, AL_L, b);
    if (ch) job_sync();
    status_panel();
}

/* ---------- таблица шагов ---------- */
void scr_pitch(void)
{
    static bool inch;
    static float custom;
    static const float met[] = { 0.2f, 0.25f, 0.3f, 0.35f, 0.4f, 0.45f, 0.5f, 0.6f, 0.7f, 0.75f, 0.8f, 1.0f,
                                 1.25f, 1.5f, 1.75f, 2.0f, 2.5f, 3.0f };
    static const float tpi[] = { 40, 36, 32, 28, 27, 26, 24, 22, 20, 19, 18, 16, 14, 13, 12, 11, 10, 9, 8, 7, 6 };
    char t[12];
    gfx_fill(0, 0, LCD_W, LCD_H, C_BG, 0);
    if (header("Шаг резьбы", true)) { ui_goto(ui_back_to); return; }
    if (ui_entered()) inch = th_tpi > 0;
    if (btn(8, 48, 150, 38, "Метрическая", inch ? ST_NORM : ST_SEL)) inch = false;
    if (btn(164, 48, 150, 38, "Дюймовая TPI", inch ? ST_SEL : ST_NORM)) inch = true;
    if (btn(320, 48, 152, 38, "Другой…", ST_NORM)) { custom = inch ? 20 : 1.0f; ui_edit(&custom, inch ? "Ниток на дюйм" : "Шаг, мм", inch ? 2 : 0.1f, inch ? 80 : 6, inch ? 1 : 3); }
    if (ui_edited(&custom)) {
        if (inch) th_tpi = custom; else { th_tpi = 0; th_pitch = custom; }
        job_sync(); ui_goto(SCR_THREAD); return;
    }
    int n = inch ? (int)(sizeof tpi / sizeof tpi[0]) : (int)(sizeof met / sizeof met[0]);
    for (int i = 0; i < n; i++) {
        int x = 8 + (i % 6) * 78, y = 94 + (i / 6) * 56;
        float v = inch ? tpi[i] : met[i];
        bool sel = inch ? (th_tpi == v) : (th_tpi == 0 && fabsf(th_pitch - v) < 1e-4f);
        if (btn(x, y, 72, 50, ftoa_s(t, v, inch ? 0 : (v * 10 == floorf(v * 10) ? 1 : 2)), sel ? ST_ACC : ST_NORM)) {
            if (inch) th_tpi = v; else { th_tpi = 0; th_pitch = v; }
            float mx = thread_max_rpm(inch ? 25.4f / v : v);
            if (f_rpm > mx) { f_rpm = mx; sp_set_rpm(f_rpm); }
            job_sync();
            ui_goto(SCR_THREAD);
            return;
        }
    }
}

/* ---------- ЧПУ / флешка ---------- */
void scr_cnc(void)
{
    static int scroll, sel = -1;
    char b[160], t[16];
    gfx_fill(0, 0, LCD_W, LCD_H, C_BG, 0);
    gcstate_t gs = gc_state();
    bool run = gc_active() || gs == GC_DONE || gs == GC_ERR;
    if (header(run ? gc_name() : "ЧПУ — флешка", !gc_active())) {
        if (gs == GC_DONE || gs == GC_ERR) gc_abort();
        ui_goto(SCR_MAIN);
        return;
    }
    if (!usb_mounted() && !run) {
        gfx_text(0, 120, LCD_W, 40, &font_l, C_DIM, AL_C, "Вставьте флешку");
        return;
    }

    if (run) {
        panel(8, 48, 300, 150);
        dro_big(20, 56, 276, AX_Z, &font_xl);
        if (CFG.x_enabled) dro_big(20, 116, 276, AX_X, &font_xl);
        snprintf(b, sizeof b, "Строка %lu", (unsigned long)gc_line());
        gfx_text(16, 204, 292, 24, &font_m, C_ACC, AL_L, b);
        gfx_text(16, 230, 292, 24, &font_s, C_TEXT, AL_L, gc_text());
        gfx_text(16, 256, 292, 56, &font_s, gs == GC_ERR ? C_RED : C_YEL, AL_L, gc_msg());
        panel(316, 48, 156, 266);
        static const char *sn[] = { "Нет", "Работа", "Пауза", "Ожидание", "Готово", "Ошибка" };
        gfx_text(326, 56, 136, 30, &font_m, C_TEXT, AL_C, sn[gs]);
        gfx_textf(326, 92, 136, 30, &font_m, sp_running() ? C_GREEN : C_DIM, AL_C, "%d об/мин", (int)(fabsf(sp_rpm()) + 0.5f));
        if (gs == GC_RUN) { if (btn(324, 140, 140, 70, "❙❙ Пауза", ST_BLUE)) gc_hold(); }
        else if (gs == GC_HOLD || gs == GC_WAIT) { if (btn(324, 140, 140, 70, "▶ Дальше", ST_GREEN)) gc_resume(); }
        if (gc_active()) { if (btn(324, 220, 140, 86, "■  Стоп", ST_RED)) gc_abort(); }
        else if (btn(324, 220, 140, 86, "Закрыть", ST_NORM)) gc_abort();
        if ((ui_joy_events() & IN_JB) && gs == GC_HOLD) gc_resume();
        return;
    }

    int nf = usb_file_count();
    gfx_text(12, 44, 296, 24, &font_s, C_DIM, AL_L, nf ? "Программы в корне флешки:" : "Нет файлов .nc .ngc .gcode .tap");
    panel(8, 68, 300, 246);
    gfx_clip(10, 70, 296, 242);
    int first = scroll;
    for (int i = first; i < nf && i < first + 5; i++) {
        int y = 72 + (i - first) * 48;
        if (btn(14, y, 288, 44, usb_file_name(i), i == sel ? ST_SEL : ST_NORM)) sel = i;
    }
    gfx_noclip();
    if (nf > 5) {
        if (btn(256, 72, 46, 30, "▲", ST_NORM) && scroll > 0) scroll--;
        if (btn(256, 280, 46, 30, "▼", ST_NORM) && scroll < nf - 5) scroll++;
    }
    panel(316, 48, 156, 266);
    snprintf(b, sizeof b, "Z %s", ftoa_s(t, mot_work(AX_Z), 3));
    gfx_text(324, 52, 140, 26, &font_m, C_TEXT, AL_L, b);
    if (CFG.x_enabled) { snprintf(b, sizeof b, "X %s", ftoa_s(t, mot_work(AX_X), 3)); gfx_text(324, 76, 140, 26, &font_m, C_TEXT, AL_L, b); }
    if (btn(322, 104, 70, 36, "Z=0", ST_NORM)) mot_set_work(AX_Z, 0);
    if (CFG.x_enabled && btn(396, 104, 70, 36, "X=0", ST_NORM)) mot_set_work(AX_X, 0);
    if (sel >= 0 && sel < nf) {
        if (btn(322, 146, 144, 56, "▶  Запуск", ST_GREEN)) {
            if (!usb_run(usb_file_name(sel))) ui_message("Не удалось открыть файл");
        }
    }
    if (btn2(322, 208, 144, 48, "Импорт", "с флешки", ST_NORM)) {
        usb_import(b, sizeof b);
        ui_message(b);
    }
    if (btn2(322, 260, 144, 48, "Экспорт", "на флешку", ST_NORM)) {
        usb_export(b, sizeof b);
        ui_message(b);
    }
}
