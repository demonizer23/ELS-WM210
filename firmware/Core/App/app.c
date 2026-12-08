#include <math.h>
#include "app.h"
#include "hw.h"
#include "config.h"
#include "motion.h"
#include "spindle.h"
#include "inputs.h"
#include "ops.h"
#include "gcode.h"
#include "lcd.h"
#include "gfx.h"
#include "ui.h"
#include "usbdisk.h"

rt_t g_rt;
volatile bool g_ui_jog, g_ui_ops;
static bool jogging[AX_NUM];

/* ---- аналоговый джойстик: 3 потенциометра 10 кОм ---- */
enum { J_Z = 0, J_X, J_TW };
static const uint8_t joy_ch[3] = { 2, 3, 0 };       /* PA2 — X (ось Z), PA3 — Y (ось X), PA0 — твист */
static volatile uint16_t joy_raw[3];
static uint16_t joy_c[3] = { 2048, 2048, 2048 };

static void joy_calibrate(void)                    /* центр — при включении, джойстик не трогать */
{
    for (int i = 0; i < 3; i++) {
        uint32_t s = 0;
        for (int n = 0; n < 32; n++) s += hw_adc(joy_ch[i]);
        s /= 32;
        joy_c[i] = (s > 1400 && s < 2700) ? (uint16_t)s : 2048;   /* отклонён при включении — берём середину */
        joy_raw[i] = (uint16_t)s;
    }
}

/* -1..1 с мёртвой зоной и квадратичной кривой (точнее на малых отклонениях) */
static float joy_k(int i)
{
    float d = (float)joy_raw[i] - (float)joy_c[i];
    float span = d > 0 ? 4095.0f - joy_c[i] : (float)joy_c[i];
    float k = d / (span * 0.95f);
    float dz = CFG.joy_dead / 100.0f;
    float a = fabsf(k);
    if (a <= dz) return 0;
    a = (a - dz) / (1.0f - dz);
    if (a > 1) a = 1;
    a *= a;
    return k > 0 ? a : -a;
}

static bool joy_active(void) { return joy_k(J_Z) != 0 || (CFG.x_enabled && joy_k(J_X) != 0); }

float app_feed_override(void) { return 1.0f + joy_k(J_TW); }

void app_apply_material(int idx, bool set_rpm)
{
    if (idx < 0 || idx >= g_cfg.nmat) return;
    const material_t *m = &g_cfg.mat[idx];
    g_rt.mat = (int8_t)idx;
    g_rt.feed = (g_rt.finish ? m->f_fin : m->f_rough) / 1000.0f;
    if (set_rpm) sp_set_rpm(m->vc ? rpm_from_vc(m->vc, g_rt.dia) : m->rpm);
}

void app_init(void)
{
    hw_init();
    joy_calibrate();
    cfg_load();
    mot_init();
    sp_init();
    g_rt.dia = CFG.diameter;
    g_rt.op = -1;
    app_apply_material(1, false);
    sp_knob(true);
    lcd_init();
    gfx_init();
    ui_init();
    usb_init();
    hw_start_isr();
}

void app_loop(void)
{
    static uint32_t t_adc, t_led;
    uint32_t now = hw_ms();
    if (now - t_adc >= 5) {
        t_adc = now;
        sp_pot(hw_adc(1));
        for (int i = 0; i < 3; i++) joy_raw[i] = hw_adc(joy_ch[i]);
    }
    if (now - t_led >= (ops_moving() || gc_active() ? 100u : 500u)) {
        static bool l;
        t_led = now; l = !l; hw_led(l);
    }
    usb_poll();
    gc_feed();
    cfg_poll();
    ui_poll();
}

static void jog_tick(uint32_t st)
{
    if (!g_ui_jog || ops_moving() || gc_active()) {
        for (int i = 0; i < AX_NUM; i++) {
            if (jogging[i]) { mot_stop((uint8_t)i); jogging[i] = false; }
        }
        return;
    }
    float rpm = fabsf(sp_rpm());
    for (int i = 0; i < AX_NUM; i++) {
        float k = (i == AX_Z) ? joy_k(J_Z) : (CFG.x_enabled ? -joy_k(J_X) : 0);  /* от себя = к центру (-X) */
        if ((i == AX_Z && CFG.joy_inv_z) || (i == AX_X && CFG.joy_inv_x)) k = -k;
        if (k != 0) {
            /* полный наклон = заданная подача (мм/об) × коррекция твистом; с кнопкой — ускоренный */
            float v;
            if (st & IN_JB)     v = CFG.rapid[i];
            else if (rpm > 10)  v = g_rt.feed * rpm / 60.0f * app_feed_override();
            else                v = CFG.jog_feed / 60.0f * app_feed_override();
            mot_vel((uint8_t)i, k * v);
            jogging[i] = true;
        } else if (jogging[i]) {
            mot_stop((uint8_t)i);
            jogging[i] = false;
        }
    }
}

void app_tick_1khz(void)
{
    uint32_t pr = in_tick_1k();
    uint32_t st = in_state();
    sp_tick_1k();

    if (pr & IN_START) {
        if (ops_moving() || gc_active()) {      /* аварийно: стоп всего */
            ops_abort();
            gc_abort();
            mot_stop_all();
            sp_stop();
        } else if (sp_running()) sp_stop();
        else sp_start();
    }
    if ((pr & IN_JB) && !joy_active()) {
        if (gc_state() == GC_WAIT)                 gc_resume();
        else if (g_ui_ops && ops_waiting_button()) ops_confirm();
        else                                       in_post_ui(IN_JB);
    }
    ops_tick_1k();
    gc_tick_1k();
    jog_tick(st);
}
