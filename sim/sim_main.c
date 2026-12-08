/* ПК-симулятор: прогоняет прошивку, нажимает на экран, сохраняет скриншоты (PPM) */
#include <stdio.h>
#include <string.h>
#include "app.h"
#include "hw.h"
#include "ui.h"
#include "config.h"
#include "motion.h"
#include "spindle.h"
#include "ops.h"
#include "gcode.h"
#include "usb_host.h"
extern uint16_t sim_fb[LCD_H][LCD_W];
extern int sim_touch_down; extern uint16_t sim_tx, sim_ty;
extern uint16_t sim_adc[4];
extern uint32_t sim_ms_ctr, sim_inputs, sim_tick; extern double sim_enc; extern uint16_t sim_pot;
extern ApplicationTypeDef Appli_state;
static double rpm_phys;

static void run(int ms)
{
    for (int i = 0; i < ms; i++) {
        double tgt = sp_running() ? sp_target() : 0;
        rpm_phys += (tgt - rpm_phys) * 0.003;
        for (int t = 0; t < 50; t++) { sim_enc += rpm_phys / 60.0 * 4000.0 / 50000.0; sim_tick++; motion_step_isr(); }
        sim_ms_ctr++;
        app_tick_1khz();
        app_loop();
    }
}
static void tap(int x, int y) { sim_tx = x; sim_ty = y; sim_touch_down = 1; run(80); sim_touch_down = 0; run(120); }
static void press(uint32_t in, int ms)
{
    /* джойстик теперь аналоговый: IN_JL/IN_JR имитируем полным наклоном по X */
    if (in == IN_JL || in == IN_JR) { sim_adc[2] = in == IN_JL ? 0 : 4095; run(ms); sim_adc[2] = 2048; run(60); return; }
    sim_inputs |= in; run(ms); sim_inputs &= ~in; run(60);
}
static void shot(const char *name)
{
    char fn[128]; snprintf(fn, sizeof fn, "shots/%s.ppm", name);
    FILE *f = fopen(fn, "wb"); fprintf(f, "P6 %d %d 255\n", LCD_W, LCD_H);
    for (int y = 0; y < LCD_H; y++) for (int x = 0; x < LCD_W; x++) {
        uint16_t c = sim_fb[y][x];
        unsigned char p[3] = { (unsigned char)(((c >> 11) & 31) * 255 / 31), (unsigned char)(((c >> 5) & 63) * 255 / 63), (unsigned char)((c & 31) * 255 / 31) };
        fwrite(p, 1, 3, f);
    }
    fclose(f);
    printf("shot %s  [ops state %d, rpm %.0f, Z %.3f]\n", name, ops_state(), sp_rpm(), mot_work(AX_Z));
}

int main(void)
{
    app_init();
    run(300);
    shot("01_main");
    tap(120, 285);  run(100); shot("02_materials");
    tap(240, 44 + 58 * 2 + 20); run(100); shot("03_turn");          /* Сталь 40Х -> точение */
    press(IN_START, 30); run(1500);                                  /* пуск шпинделя */
    press(IN_JL, 800); run(300); shot("04_turn_running");
    tap(30, 20); run(100);                                           /* назад */
    tap(358, 285); run(100); shot("05_operations");
    tap(240, 44 + 58 * 2 + 20); run(100);                            /* Проточка коллектора */
    tap(268, 68); run(50);                                           /* начало = здесь */
    press(IN_JL, 1500); run(100);                                    /* к патрону ~ */
    tap(268, 114); run(50);                                          /* конец = здесь */
    press(IN_JR, 1500); run(100);
    press(IN_JB, 30); run(200); shot("06_pass_running");
    for (int i = 0; i < 400 && ops_state() != OS_WAIT; i++) run(50);
    shot("07_pass_wait");
    tap(30, 20); run(100);
    tap(360, 100); run(200);                                         /* плитка «Резьба метрическая» -> таблица шагов */
    shot("08_pitch");
    tap(8 + 1 * 78 + 30, 94 + 2 * 56 + 20); run(100);                /* 1.5 */
    shot("09_thread");
    tap(30, 20); run(100);
    tap(24, 20); run(200); shot("10_settings");
    tap(240, 44 + 22); run(100); shot("11_keypad");
    tap(400, 190); run(100); tap(30, 20); run(200);
    /* флешка */
    Appli_state = APPLICATION_READY; run(300); shot("12_cnc_files");
    tap(150, 72 + 20); run(100);
    sp_stop(); run(2000);
    tap(394, 174); run(500); shot("13_cnc_run");
    for (int i = 0; i < 2000 && gc_active(); i++) run(50);
    run(200);
    printf("gcode: state %d msg '%s'\n", gc_state(), gc_msg());
    shot("14_cnc_done");
    tap(394, 250); run(100);
    tap(394, 284); run(300); shot("15_export");
    return 0;
}
