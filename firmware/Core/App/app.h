/* Точка входа приложения. В main.c (CubeMX):
 *   USER CODE BEGIN 2:  app_init();
 *   в while(1) после MX_USB_HOST_Process():  app_loop();
 */
#ifndef APP_H
#define APP_H
#include "app_config.h"

typedef struct {
    int8_t   mat;          /* текущий материал */
    bool     finish;       /* чистовая подача */
    float    feed;         /* текущая подача, мм/об (джойстик) */
    float    dia;          /* Ø заготовки, мм */
    int8_t   op;           /* открытая операция */
} rt_t;

extern rt_t g_rt;
extern volatile bool g_ui_jog;   /* джойстик двигает оси (экран это разрешает) */
extern volatile bool g_ui_ops;   /* открыт экран цикла — кнопка джойстика = «проход» */

void app_init(void);
void app_loop(void);
void app_apply_material(int idx, bool set_rpm);
float app_feed_override(void);   /* твист джойстика: 0..2 (1 = 100 %) */
#endif
