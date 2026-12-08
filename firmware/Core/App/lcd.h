#ifndef LCD_DRV_H
#define LCD_DRV_H
#include "app_config.h"
void lcd_init(void);
bool touch_get(int *x, int *y);
#endif
