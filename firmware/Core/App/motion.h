/* Генератор шагов и следящий контур осей.
 * Режимы оси:
 *  VEL  — скорость (джойстик), с ограничением ускорения
 *  POS  — переезд в точку, скорость ограничена vcap (можно менять на лету)
 *  SYNC — синхронно со шпинделем (резьба): цель = старт + (энкодер - enc_start) * шаг
 *  PLAN — координатное движение G-code (цель + упреждение от планировщика 1 кГц)
 */
#ifndef MOTION_H
#define MOTION_H
#include "app_config.h"

enum { MM_IDLE = 0, MM_VEL, MM_POS, MM_SYNC, MM_PLAN };

void    mot_init(void);                    /* пересчёт из настроек */
void    mot_vel(uint8_t ax, float mm_s);   /* знаковая скорость */
void    mot_move(uint8_t ax, float mm, float speed_mm_s);
void    mot_set_vcap(uint8_t ax, float speed_mm_s);
void    mot_stop(uint8_t ax);
void    mot_stop_all(void);
bool    mot_busy(uint8_t ax);
uint8_t mot_mode(uint8_t ax);

/* синхронный проход: pitch мм/об, до end (мм машины), старт при энкодере == enc_start */
void    mot_sync(uint8_t ax, float pitch, float end_mm, int32_t enc_start, int8_t sdir, uint16_t cpr);
bool    mot_sync_started(uint8_t ax);
bool    mot_sync_done(uint8_t ax);
void    mot_sync_ff(float counts_per_tick); /* из 1 кГц */

/* координатное движение: цель на конец следующей мс */
void    mot_plan(uint8_t ax, float target_mm, float ff_mm_per_ms);

float   mot_pos(uint8_t ax);               /* мм машины (X — радиус) */
float   mot_speed(uint8_t ax);             /* мм/с */
float   mot_spm(uint8_t ax);               /* шагов на мм */

/* рабочие координаты (DRO) */
float   mot_work(uint8_t ax);              /* X — в диаметре, если включено */
void    mot_set_work(uint8_t ax, float v);
float   mot_work_to_mach(uint8_t ax, float w);
float   mot_mach_to_work(uint8_t ax, float m);

extern volatile uint32_t mot_isr_cycles;   /* отладка нагрузки */

#endif
