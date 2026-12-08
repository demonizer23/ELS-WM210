#include <math.h>
#include "motion.h"
#include "config.h"
#include "hw.h"

#define DT          (1.0f / (float)STEP_ISR_HZ)
#define VMAX_ABS    0.48f      /* шаг/тик: импульс 1 тик + пауза 1 тик */
#define KP_POS      0.02f      /* вблизи цели, 1/тик */

typedef struct {
    volatile uint8_t mode;
    volatile int32_t pos;      /* фактические шаги */
    float   acc;               /* дробная часть шага */
    float   v;                 /* шаг/тик */
    float   A;                 /* шаг/тик^2 */
    float   vmax;              /* шаг/тик */
    float   spm;               /* шаг/мм */
    uint8_t inv;
    bool    pulse, dirlvl;

    volatile float   vcmd;     /* VEL */
    volatile int32_t target;   /* POS/PLAN/SYNC база */
    volatile float   vcap;
    volatile float   ff;       /* PLAN */
    float   toff;

    volatile int32_t enc_start;
    volatile int64_t num, den;
    volatile int8_t  sdir, zdir;
    volatile int32_t send;
    volatile bool    started, sdone;
} axis_t;

static axis_t ax_[AX_NUM];
static int8_t enc_sign = 1;
static volatile float sync_cpt;     /* отсчётов энкодера за тик (знаковое) */
static float work_off[AX_NUM];      /* мм машины, соответствующие нулю DRO */
volatile uint32_t mot_isr_cycles;

static inline float fclamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

void mot_init(void)
{
    enc_sign = CFG.enc_inv ? -1 : 1;
    for (int i = 0; i < AX_NUM; i++) {
        axis_t *a = &ax_[i];
        float ratio = CFG.gear_mot[i] > 0 ? CFG.gear_screw[i] / CFG.gear_mot[i] : 1.0f;
        float lead = CFG.lead[i] > 0.01f ? CFG.lead[i] : 1.0f;
        a->spm  = CFG.motor_steps[i] * ratio / lead;
        a->A    = CFG.accel[i] * a->spm * DT * DT;
        a->vmax = fclamp(CFG.rapid[i] * a->spm * DT, 0.0001f, VMAX_ABS);
        a->inv  = CFG.inv[i];
    }
    hw_drv_enable(CFG.en_level);
}

/* коррекция по рассогласованию: минимум из «успеет остановиться», П-звена и ограничения */
static inline float corr(const axis_t *a, float e, float cap)
{
    float ae = fabsf(e);
    float c = sqrtf(2.0f * a->A * ae);
    float p = KP_POS * ae;
    if (p < c) c = p;
    if (cap < c) c = cap;
    return e >= 0 ? c : -c;
}

static inline void axis_isr(uint8_t i, int32_t enc)
{
    axis_t *a = &ax_[i];
    bool can_step = true;
    if (a->pulse) { hw_step(i, 0); a->pulse = false; can_step = false; }

    float vd = 0;
    switch (a->mode) {
    case MM_VEL:
        vd = a->vcmd;
        break;
    case MM_POS:
        vd = corr(a, (float)(a->target - a->pos) - a->acc, a->vcap);
        break;
    case MM_PLAN:
        a->toff += a->ff;
        vd = a->ff + corr(a, (float)(a->target - a->pos) + a->toff - a->acc, a->vcap);
        break;
    case MM_SYNC: {
        int32_t d = (enc - a->enc_start) * a->sdir;
        int32_t tgt = a->target;
        float ff = 0;
        if (!a->started && d >= 0) a->started = true;
        if (a->started) {
            tgt += (int32_t)((int64_t)d * a->num / a->den) * a->zdir;
            ff = sync_cpt * (float)a->sdir * (float)a->num / (float)a->den * (float)a->zdir;
            /* подход к концу: переходим в POS, чтобы остановиться точно в точке */
            float rem = (float)((a->send - a->pos) * a->zdir);
            if (rem <= a->v * a->v / (2.0f * a->A) + 2.0f) {
                a->target = a->send;
                a->vcap = a->vmax;
                a->sdone = true;
                a->mode = MM_POS;
                vd = corr(a, (float)(a->send - a->pos) - a->acc, a->vcap);
                break;
            }
        }
        vd = ff + corr(a, (float)(tgt - a->pos) - a->acc, a->vmax);
        break;
    }
    default:
        vd = 0;
        break;
    }
    vd = fclamp(vd, -a->vmax, a->vmax);
    a->v += fclamp(vd - a->v, -a->A, a->A);
    if (a->mode == MM_IDLE && fabsf(a->v) <= a->A) a->v = 0;
    a->acc += a->v;

    if (!can_step) return;
    int8_t want = a->acc >= 1.0f ? 1 : (a->acc <= -1.0f ? -1 : 0);
    if (!want) return;
    bool lvl = (want > 0) ^ (a->inv != 0);
    if (lvl != a->dirlvl) { hw_dir(i, lvl); a->dirlvl = lvl; return; } /* пауза на установку DIR */
    hw_step(i, 1);
    a->pulse = true;
    a->pos += want;
    a->acc -= (float)want;
}

void motion_step_isr(void)
{
    int32_t enc = hw_enc_count() * enc_sign;
    axis_isr(AX_Z, enc);
    if (CFG.x_enabled) axis_isr(AX_X, enc);
}

/* ---------------- команды ---------------- */
void mot_vel(uint8_t i, float mm_s)
{
    axis_t *a = &ax_[i];
    a->vcmd = fclamp(mm_s * a->spm * DT, -a->vmax, a->vmax);
    a->mode = MM_VEL;
}

void mot_move(uint8_t i, float mm, float speed)
{
    axis_t *a = &ax_[i];
    a->target = (int32_t)lroundf(mm * a->spm);
    a->vcap = fclamp(fabsf(speed) * a->spm * DT, 0, a->vmax);
    a->mode = MM_POS;
}

void mot_set_vcap(uint8_t i, float speed)
{
    axis_t *a = &ax_[i];
    a->vcap = fclamp(fabsf(speed) * a->spm * DT, 0, a->vmax);
}

void mot_stop(uint8_t i) { ax_[i].vcmd = 0; ax_[i].mode = MM_VEL; }
void mot_stop_all(void)  { for (int i = 0; i < AX_NUM; i++) mot_stop((uint8_t)i); }

bool mot_busy(uint8_t i)
{
    axis_t *a = &ax_[i];
    if (a->v != 0) return true;
    if (a->mode == MM_POS) return a->target != a->pos;
    if (a->mode == MM_VEL) return a->vcmd != 0;
    if (a->mode == MM_SYNC || a->mode == MM_PLAN) return true;
    return false;
}

uint8_t mot_mode(uint8_t i) { return ax_[i].mode; }

void mot_sync(uint8_t i, float pitch, float end_mm, int32_t enc_start, int8_t sdir, uint16_t cpr)
{
    axis_t *a = &ax_[i];
    int32_t e = (int32_t)lroundf(end_mm * a->spm);
    uint32_t irq = hw_irq_save();
    a->mode = MM_IDLE;
    a->target = a->pos;
    a->send = e;
    a->zdir = (e >= a->pos) ? 1 : -1;
    a->num = (int64_t)llroundf(fabsf(pitch) * a->spm * 1000.0f);
    a->den = (int64_t)cpr * 1000;
    a->enc_start = enc_start;
    a->sdir = sdir >= 0 ? 1 : -1;
    a->started = false;
    a->sdone = false;
    a->mode = MM_SYNC;
    hw_irq_restore(irq);
}

bool mot_sync_started(uint8_t i) { return ax_[i].started; }
bool mot_sync_done(uint8_t i)    { return ax_[i].sdone; }
void mot_sync_ff(float cpt)      { sync_cpt = cpt; }

void mot_plan(uint8_t i, float target_mm, float ff_mm_ms)
{
    axis_t *a = &ax_[i];
    float t = target_mm * a->spm;
    float f = ff_mm_ms * a->spm / (float)TICKS_PER_MS;
    uint32_t irq = hw_irq_save();
    if (a->mode != MM_PLAN) {
        a->toff = 0;
        a->vcap = a->vmax * 0.25f;
        a->ff = 0;
        a->target = (int32_t)lroundf(t);
        a->mode = MM_PLAN;
    }
    /* цель задаётся на начало интервала, ISR прибавляет ff каждый тик */
    float start = t - ff_mm_ms * a->spm;
    int32_t base = (int32_t)lroundf(start);
    a->ff = 0;
    a->toff = start - (float)base;
    a->target = base;
    a->ff = f;
    hw_irq_restore(irq);
}

float mot_pos(uint8_t i)   { return ((float)ax_[i].pos + ax_[i].acc) / ax_[i].spm; }
float mot_speed(uint8_t i) { return ax_[i].v / DT / ax_[i].spm; }
float mot_spm(uint8_t i)   { return ax_[i].spm; }

float mot_mach_to_work(uint8_t i, float m)
{
    float w = m - work_off[i];
    if (i == AX_X && CFG.x_diam) w *= 2.0f;
    return w;
}
float mot_work_to_mach(uint8_t i, float w)
{
    if (i == AX_X && CFG.x_diam) w *= 0.5f;
    return w + work_off[i];
}
float mot_work(uint8_t i) { return mot_mach_to_work(i, mot_pos(i)); }
void  mot_set_work(uint8_t i, float v)
{
    if (i == AX_X && CFG.x_diam) v *= 0.5f;
    work_off[i] = mot_pos(i) - v;
}
