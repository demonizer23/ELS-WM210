/* Внутреннее API интерфейса (общие виджеты для экранов) */
#ifndef UI_INT_H
#define UI_INT_H
#include "ui.h"
#include "gfx.h"
#include "util.h"

#define C_BG      RGB(13, 16, 21)
#define C_PANEL   RGB(27, 32, 40)
#define C_PANEL2  RGB(38, 44, 55)
#define C_LINE    RGB(55, 63, 76)
#define C_TEXT    RGB(234, 238, 244)
#define C_DIM     RGB(140, 150, 168)
#define C_ACC     RGB(255, 140, 0)
#define C_ACC_D   RGB(214, 92, 0)
#define C_BLUE    RGB(47, 150, 230)
#define C_BLUE_D  RGB(28, 92, 170)
#define C_GREEN   RGB(40, 180, 100)
#define C_GREEN_D RGB(22, 120, 66)
#define C_RED     RGB(235, 80, 80)
#define C_RED_D   RGB(170, 40, 46)
#define C_TEAL    RGB(0, 175, 160)
#define C_TEAL_D  RGB(0, 110, 104)
#define C_PURP    RGB(150, 100, 230)
#define C_PURP_D  RGB(90, 56, 160)
#define C_YEL     RGB(245, 205, 80)

enum { ST_NORM = 0, ST_ACC, ST_GREEN, ST_RED, ST_BLUE, ST_TEAL, ST_GHOST, ST_SEL };

/* ядро */
extern uint32_t ui_now;
uint16_t ui_id(void);
bool     ui_hit(uint16_t id, int x, int y, int w, int h);  /* регистрирует зону, true = клик */
bool     ui_down(uint16_t id);                              /* сейчас нажата */
bool     ui_touching(void);
int      ui_touch_y(void);
int      ui_drag_dy(void);                                  /* смещение перетаскивания */
bool     ui_dragging(void);
bool     ui_released_at(int *x, int *y);                    /* отпускание без перетаскивания */
uint32_t ui_joy_events(void);                               /* IN_JB и т.п. для экрана */
bool     ui_entered(void);                                  /* первый кадр экрана */

/* виджеты */
bool     btn(int x, int y, int w, int h, const char *label, int style);
bool     btn2(int x, int y, int w, int h, const char *label, const char *sub, int style);
bool     header(const char *title, bool back);
void     panel(int x, int y, int w, int h);
void     pill_rpm(int x, int y);
bool     field(int x, int y, int w, int h, const char *label, const char *value);

/* клавиатура */
void     ui_edit(float *v, const char *title, float min, float max, int dec);
bool     ui_edited(const void *p);

/* экраны */
void     scr_main(void);
void     scr_mats(void);
void     scr_ops(void);
void     scr_turn(void);
void     scr_pass(void);
void     scr_thread(void);
void     scr_pitch(void);
void     scr_cnc(void);
void     scr_settings(void);
void     scr_keypad(void);

extern scr_t ui_back_to;      /* куда вернуться из выбора материала/шага */
extern bool  ui_mat_picked;   /* в операции выбран другой материал */
#endif
