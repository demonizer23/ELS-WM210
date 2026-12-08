/* Циклы с проходами: проточка коллектора, обрезка, резьба.
 * Проход -> (отвод X) -> возврат в начало (с выборкой люфта) -> ожидание кнопки -> следующий проход.
 * Шпиндель при этом не останавливается. */
#ifndef OPS_H
#define OPS_H
#include "app_config.h"

typedef enum {
    OS_IDLE = 0, OS_APPROACH, OS_TO_START, OS_XIN, OS_PASS, OS_XOUT,
    OS_WAIT_RET, OS_RET, OS_RET_BL, OS_WAIT, OS_ERR
} ostate_t;

typedef struct {
    uint8_t type;        /* OPT_PASS / OPT_THREAD */
    uint8_t axis;        /* ось прохода */
    float   start, end;  /* мм машины */
    float   feed;        /* мм/об (OPT_PASS) */
    float   pitch;       /* мм (OPT_THREAD) */
    uint8_t starts, start_idx;
    bool    auto_return; /* возвращаться сразу или ждать кнопку (для ручного отвода резца) */
    float   infeed;      /* авто-врезание осью X за проход, мм (0 — вручную) */
    float   depth;       /* полная глубина, мм */
    float   xret;        /* отвод X при возврате, мм */
} ops_job_t;

void        ops_begin(const ops_job_t *j);
void        ops_update(const ops_job_t *j);   /* правка параметров без сброса фазы */
void        ops_confirm(void);
void        ops_abort(void);
void        ops_tick_1k(void);
ostate_t    ops_state(void);
bool        ops_moving(void);                 /* машина движется по циклу */
bool        ops_waiting_button(void);
uint16_t    ops_passes(void);
void        ops_reset_count(void);
float       ops_depth(void);
const char *ops_error(void);
float       thread_max_rpm(float pitch);
#endif
