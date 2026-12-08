#include <math.h>
#include <string.h>
#include "ops.h"
#include "motion.h"
#include "spindle.h"
#include "config.h"

static ops_job_t J;
static volatile ostate_t st = OS_IDLE;
static volatile bool req_confirm, req_abort;
static uint16_t passes;
static int32_t phase_ref;
static bool phase_set;
static float xref, depth_cur;
static bool xauto;
static const char *err;
static int8_t dir;

#define BL_SPEED_K 0.3f

float thread_max_rpm(float pitch)
{
    if (pitch <= 0) return CFG.rpm_max;
    float r = 0.7f * CFG.rapid[AX_Z] * 60.0f / pitch;
    return r > CFG.rpm_max ? CFG.rpm_max : r;
}

void ops_begin(const ops_job_t *j)
{
    J = *j;
    st = OS_IDLE;
    passes = 0;
    phase_set = false;
    depth_cur = 0;
    err = 0;
}

void ops_update(const ops_job_t *j)
{
    bool phase_keep = (j->pitch == J.pitch && j->starts == J.starts);
    J = *j;
    if (!phase_keep) phase_set = false;
}

void ops_confirm(void)       { req_confirm = true; }
void ops_abort(void)         { req_abort = true; }
ostate_t ops_state(void)     { return st; }
uint16_t ops_passes(void)    { return passes; }
void ops_reset_count(void)   { passes = 0; depth_cur = 0; phase_set = false; }
float ops_depth(void)        { return depth_cur; }
const char *ops_error(void)  { return err; }
bool ops_waiting_button(void){ return st == OS_IDLE || st == OS_WAIT || st == OS_WAIT_RET || st == OS_ERR; }
bool ops_moving(void)        { return !ops_waiting_button(); }

static void fail(const char *m) { mot_stop_all(); err = m; st = OS_ERR; }

static int32_t ceil_div(int32_t a, int32_t d) { return a >= 0 ? (a + d - 1) / d : -((-a) / d); }

static bool at(uint8_t ax, float p) { return fabsf(mot_pos(ax) - p) < 0.002f && !mot_busy(ax); }

static void start_pass(void)
{
    uint8_t a = J.axis;
    float rpm = sp_rpm();
    if (J.type == OPT_THREAD) {
        uint16_t cpr = sp_cpr();
        int8_t sdir = rpm >= 0 ? 1 : -1;
        if (!phase_set) { phase_ref = sp_enc(); phase_set = true; }
        int32_t base = phase_ref + (int32_t)((uint32_t)cpr * J.start_idx / (J.starts ? J.starts : 1));
        int32_t cur = sp_enc(), margin = cpr / 8, k, es;
        if (sdir > 0) { k = ceil_div((cur + margin) - base, cpr); es = base + k * cpr; }
        else          { k = ceil_div(base - (cur - margin), cpr); es = base - k * cpr; }
        mot_sync(a, J.pitch, J.end, es, sdir, cpr);
    } else {
        mot_move(a, J.end, J.feed * fabsf(rpm) / 60.0f);
    }
    st = OS_PASS;
}

static void go_return(void)
{
    mot_move(J.axis, J.start - dir * CFG.backlash[J.axis], CFG.rapid[J.axis]);
    st = OS_RET;
}

static void begin_cycle(void)
{
    err = 0;
    uint8_t a = J.axis;
    if (fabsf(J.end - J.start) < 0.01f) { fail("Начало и конец совпадают"); return; }
    if (fabsf(sp_rpm()) < 5.0f)        { fail("Включите шпиндель"); return; }
    if (J.type == OPT_THREAD) {
        if (J.pitch <= 0) { fail("Не задан шаг"); return; }
        if (fabsf(sp_rpm()) > thread_max_rpm(J.pitch)) { fail("Слишком высокие обороты для шага"); return; }
    }
    dir = (J.end > J.start) ? 1 : -1;
    xauto = CFG.x_enabled && a == AX_Z && J.infeed > 0;
    if (xauto && passes == 0 && depth_cur == 0) xref = mot_pos(AX_X);
    if (xauto) {
        depth_cur += J.infeed;
        if (depth_cur > J.depth && J.depth > 0) depth_cur = J.depth;
    }
    if (at(a, J.start)) {
        if (xauto) { mot_move(AX_X, xref - depth_cur, CFG.rapid[AX_X] * BL_SPEED_K); st = OS_XIN; }
        else start_pass();
    } else {
        mot_move(a, J.start - dir * CFG.backlash[a], CFG.rapid[a]);
        st = OS_APPROACH;
    }
}

void ops_tick_1k(void)
{
    if (req_abort) {
        req_abort = false;
        req_confirm = false;
        if (st != OS_IDLE) mot_stop_all();
        st = OS_IDLE;
        err = 0;
        return;
    }
    bool conf = req_confirm;
    req_confirm = false;
    uint8_t a = J.axis;

    switch (st) {
    case OS_IDLE:
    case OS_WAIT:
        if (conf) begin_cycle();
        break;
    case OS_ERR:
        if (conf) { st = OS_IDLE; err = 0; }
        break;
    case OS_APPROACH:
        if (!mot_busy(a)) { mot_move(a, J.start, CFG.rapid[a] * BL_SPEED_K); st = OS_TO_START; }
        break;
    case OS_TO_START:
        if (!mot_busy(a)) {
            if (xauto) { mot_move(AX_X, xref - depth_cur, CFG.rapid[AX_X] * BL_SPEED_K); st = OS_XIN; }
            else start_pass();
        }
        break;
    case OS_XIN:
        if (!mot_busy(AX_X)) start_pass();
        break;
    case OS_PASS:
        if (J.type == OPT_THREAD) {
            if (mot_sync_done(a) && !mot_busy(a)) goto pass_done;
        } else {
            mot_set_vcap(a, J.feed * fabsf(sp_rpm()) / 60.0f);
            if (!mot_busy(a)) goto pass_done;
        }
        break;
    pass_done:
        passes++;
        if (xauto) { mot_move(AX_X, xref + J.xret, CFG.rapid[AX_X]); st = OS_XOUT; }
        else if (J.auto_return) go_return();
        else st = OS_WAIT_RET;
        break;
    case OS_XOUT:
        if (!mot_busy(AX_X)) go_return();
        break;
    case OS_WAIT_RET:
        if (conf) go_return();
        break;
    case OS_RET:
        if (!mot_busy(a)) { mot_move(a, J.start, CFG.rapid[a] * BL_SPEED_K); st = OS_RET_BL; }
        break;
    case OS_RET_BL:
        if (!mot_busy(a)) st = OS_WAIT;
        break;
    }
}
