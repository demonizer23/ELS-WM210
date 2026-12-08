#ifndef SPINDLE_H
#define SPINDLE_H
#include "app_config.h"

void     sp_init(void);
void     sp_tick_1k(void);          /* измерение оборотов, регулятор */
void     sp_pot(uint16_t adc);      /* из главного цикла */
float    sp_rpm(void);              /* знаковые обороты (+ = прямое вращение) */
int32_t  sp_enc(void);              /* счётчик энкодера с учётом инверсии */
uint16_t sp_cpr(void);              /* отсчётов на оборот (ppr*4) */
void     sp_set_rpm(float rpm);     /* обороты из каталога */
void     sp_knob(bool on);          /* управление ручкой */
bool     sp_is_knob(void);
float    sp_target(void);
float    sp_knob_rpm(void);
bool     sp_running(void);
void     sp_start(void);
void     sp_stop(void);
float    rpm_from_vc(float vc_m_min, float dia_mm);
#endif
