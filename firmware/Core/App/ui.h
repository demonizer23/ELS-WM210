#ifndef UI_H
#define UI_H
#include "app_config.h"

typedef enum {
    SCR_MAIN = 0, SCR_MATS, SCR_OPS, SCR_TURN, SCR_PASS, SCR_THREAD, SCR_PITCH,
    SCR_CNC, SCR_SETTINGS, SCR_KEYPAD
} scr_t;

void ui_init(void);
void ui_poll(void);
void ui_goto(scr_t s);
scr_t ui_screen(void);
void ui_message(const char *text);                     /* модальное сообщение */
void ui_progress(const char *title, const char *text, int pct); /* синхронная отрисовка */
void ui_open_op(int idx);
#endif
