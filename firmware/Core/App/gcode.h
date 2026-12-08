/* Простой интерпретатор G-code для токарного станка (плоскость ZX).
 * G0 G1 G2 G3 (I K / R) G4 G20 G21 G28 G33 (K=шаг) G90 G91 G92 G94 G95
 * M0 M1 M2 M3 M4 M5 M6 M30, S, F, T. X — в диаметрах (настройка), I — всегда радиус. */
#ifndef GCODE_H
#define GCODE_H
#include "app_config.h"

typedef enum { GC_IDLE = 0, GC_RUN, GC_HOLD, GC_WAIT, GC_DONE, GC_ERR } gcstate_t;
typedef int (*gc_reader_t)(char *buf, int max);   /* длина строки или -1 = конец файла */

bool        gc_start(gc_reader_t rd, const char *name);
void        gc_feed(void);          /* главный цикл: чтение и разбор */
void        gc_tick_1k(void);       /* исполнение */
void        gc_hold(void);
void        gc_resume(void);
void        gc_abort(void);
gcstate_t   gc_state(void);
bool        gc_active(void);
uint32_t    gc_line(void);
uint32_t    gc_lines_read(void);
const char *gc_text(void);
const char *gc_msg(void);
const char *gc_name(void);
#endif
