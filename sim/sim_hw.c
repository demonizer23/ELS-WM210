/* Аппаратный слой для ПК: эмулирует энкодер, считает шаги, рендерит экран в буфер */
#include <string.h>
#include <stdio.h>
#include "hw.h"

double   sim_enc = 0;            /* позиция энкодера (отсчёты), задаётся тестом */
int32_t  sim_steps[AX_NUM];      /* шаги, «принятые драйвером» */
int      sim_dir[AX_NUM];
int      sim_step_lvl[AX_NUM];
uint32_t sim_dir_change_tick[AX_NUM], sim_tick, sim_dir_violations;
uint32_t sim_inputs;
uint16_t sim_pot = 2000;
uint16_t sim_adc[4] = { 2048, 2000, 2048, 2048 };   /* твист, ручка, джойстик X, Y */
uint32_t sim_ms_ctr;
uint16_t sim_fb[LCD_H][LCD_W];
int      sim_touch_down; uint16_t sim_tx, sim_ty;
uint8_t  sim_flash[8 * 1024 * 1024];

void     hw_init(void) { memset(sim_flash, 0xFF, sizeof sim_flash); }
void     hw_start_isr(void) {}
int32_t  hw_enc_count(void) { return (int32_t)(int64_t)sim_enc; }
void hw_step(uint8_t ax, bool level)
{
    if (level && !sim_step_lvl[ax]) {
        if (sim_tick - sim_dir_change_tick[ax] < 1) sim_dir_violations++;
        sim_steps[ax] += sim_dir[ax] ? 1 : -1;
    }
    sim_step_lvl[ax] = level;
}
void hw_dir(uint8_t ax, bool level)
{
    if ((int)level != sim_dir[ax]) sim_dir_change_tick[ax] = sim_tick;
    sim_dir[ax] = level;
}
void     hw_drv_enable(bool en) { (void)en; }
uint32_t hw_inputs_raw(void) { return sim_inputs; }
uint16_t hw_adc(uint8_t ch) { return ch == 1 ? sim_pot : sim_adc[ch & 3]; }
void     hw_pwm_spindle(uint16_t p) { (void)p; }
void     hw_run(bool on) { (void)on; }
void     hw_led(bool on) { (void)on; }

static uint16_t wx0, wy0, wx1, wy1, cx, cy;
void hw_lcd_cmd(uint8_t c, const uint8_t *d, int n) { (void)c; (void)d; (void)n; }
void hw_lcd_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{ wx0 = x0; wy0 = y0; wx1 = x1; wy1 = y1; cx = x0; cy = y0; }
void hw_lcd_dma(const uint16_t *px, uint32_t n)
{
    while (n--) {
        if (cy < LCD_H && cx < LCD_W) sim_fb[cy][cx] = *px;
        px++;
        if (++cx > wx1) { cx = wx0; cy++; }
    }
}
void hw_lcd_wait(void) {}

/* флеш W25Q64: минимальный эмулятор команд 03/02/20/D8/05/06/9F */
static int fl_state, fl_cmd, fl_n; static uint32_t fl_addr;
void hw_fl_cs(bool a) { if (a) { fl_state = 1; fl_n = 0; } else fl_state = 0; }
uint8_t hw_fl_xfer(uint8_t b)
{
    if (!fl_state) return 0xFF;
    if (fl_n == 0) {
        fl_cmd = b; fl_n = 1; fl_addr = 0;
        return 0xFF;
    }
    if (fl_cmd == 0x9F) { fl_n++; return fl_n == 2 ? 0xEF : fl_n == 3 ? 0x40 : 0x17; }
    if (fl_cmd == 0x05) return 0;
    if (fl_n < 4) { fl_addr = (fl_addr << 8) | b; fl_n++;
        if (fl_n == 4) {
            if (fl_cmd == 0x20) memset(&sim_flash[fl_addr & ~0xFFFu], 0xFF, 4096);
            if (fl_cmd == 0xD8) memset(&sim_flash[fl_addr & ~0xFFFFu], 0xFF, 65536);
        }
        return 0xFF; }
    if (fl_cmd == 0x03) return sim_flash[(fl_addr++) & 0x7FFFFF];
    if (fl_cmd == 0x02) { sim_flash[fl_addr & 0x7FFFFF] &= b;
        fl_addr = (fl_addr & ~0xFFu) | ((fl_addr + 1) & 0xFFu); return 0xFF; }
    return 0xFF;
}

bool hw_touch_read(uint16_t *x, uint16_t *y)
{
    if (!sim_touch_down) return false;
    /* эмуляция контроллера в портретной ориентации: обратное преобразование к настройкам по умолчанию */
    *x = 319 - sim_ty;      /* обратное к: swap, inv_y */
    *y = sim_tx;
    return true;
}
uint32_t hw_irq_save(void) { return 0; }
void     hw_irq_restore(uint32_t s) { (void)s; }
uint32_t hw_ms(void) { return sim_ms_ctr; }
void     hw_delay_ms(uint32_t ms) { sim_ms_ctr += ms; }
void     hw_reset(void) { printf("RESET\n"); }
