/* ST7796U 480x320, 16 бит. Сброс — общий с NRST, поэтому программный SWRESET. */
#include "lcd.h"
#include "hw.h"
#include "config.h"

static void c(uint8_t cmd, const uint8_t *d, int n) { hw_lcd_cmd(cmd, d, n); }
#define C(cmd, ...) do { static const uint8_t _d[] = { __VA_ARGS__ }; c(cmd, _d, sizeof _d); } while (0)

void lcd_init(void)
{
    c(0x01, 0, 0); hw_delay_ms(120);
    c(0x11, 0, 0); hw_delay_ms(120);
    C(0xF0, 0xC3);
    C(0xF0, 0x96);
    static const uint8_t rot[4] = { 0x20, 0xE0, 0x60, 0xA0 };  /* MV; MV|MX|MY; MV|MX; MV|MY */
    uint8_t mad = rot[CFG.lcd_rot & 3];
    if (CFG.lcd_bgr) mad |= 0x08;
    c(0x36, &mad, 1);
    C(0x3A, 0x55);
    C(0xB4, 0x01);
    C(0xB6, 0x80, 0x02, 0x3B);
    C(0xE8, 0x40, 0x8A, 0x00, 0x00, 0x29, 0x19, 0xA5, 0x33);
    C(0xC1, 0x06);
    C(0xC2, 0xA7);
    C(0xC5, 0x18);
    hw_delay_ms(20);
    C(0xE0, 0xF0, 0x09, 0x0B, 0x06, 0x04, 0x15, 0x2F, 0x54, 0x42, 0x3C, 0x17, 0x14, 0x18, 0x1B);
    C(0xE1, 0xE0, 0x09, 0x0B, 0x06, 0x04, 0x03, 0x2B, 0x43, 0x42, 0x3B, 0x16, 0x14, 0x17, 0x1B);
    C(0xF0, 0x3C);
    C(0xF0, 0x69);
    hw_delay_ms(20);
    c(CFG.lcd_inv ? 0x21 : 0x20, 0, 0);
    c(0x29, 0, 0);
}

/* перевод сырых координат FT6336U (портрет 320x480) в экранные */
bool touch_get(int *x, int *y)
{
    uint16_t rx, ry;
    if (!hw_touch_read(&rx, &ry)) return false;
    int tx = rx, ty = ry;
    if (CFG.touch_swap) { int t = tx; tx = ty; ty = t; }
    if (CFG.touch_inv_x) tx = LCD_W - 1 - tx;
    if (CFG.touch_inv_y) ty = LCD_H - 1 - ty;
    if (tx < 0) tx = 0;
    if (ty < 0) ty = 0;
    if (tx >= LCD_W) tx = LCD_W - 1;
    if (ty >= LCD_H) ty = LCD_H - 1;
    *x = tx; *y = ty;
    return true;
}
