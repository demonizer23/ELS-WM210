#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <ctype.h>
#include "gcode.h"
#include "motion.h"
#include "spindle.h"
#include "config.h"

#define QLEN   16
#define TXTLEN 40
#define PI_F   3.14159265f

enum { GB_LINE, GB_RAPID, GB_ARC, GB_DWELL, GB_THREAD, GB_SPINDLE, GB_PAUSE, GB_END };

typedef struct {
    uint8_t  type, per_rev, sp_on;
    float    z0, x0, z1, x1;       /* мм машины, X — радиус */
    float    cz, cx, r, a0, da, len;
    float    feed;                 /* мм/с или мм/об */
    float    p;                    /* пауза, с / шаг G33 */
    float    rpm;
    uint32_t line;
    char     txt[TXTLEN];
} gblock_t;

static gblock_t q[QLEN];
static volatile uint8_t qh, qt;            /* head — запись, tail — чтение */
static gc_reader_t reader;
static volatile gcstate_t st;
static volatile bool req_hold, req_resume, req_abort, eof;
static char msg[48], name[40];
static uint32_t nline;

/* модальное состояние разборщика */
static struct {
    uint8_t motion, inc, inch, per_rev;
    float   f, s;
    float   z, x;                  /* текущее положение, мм машины */
    bool    sp_on;
} m;

/* исполнитель */
static gblock_t cur;
static bool     have;
static float    s_pos, v, zprev, xprev, lz, lx;   /* lz/lx — последняя заданная точка */
static uint32_t wait_ms;
static int32_t  phase_ref;
static bool     phase_set;
static uint8_t  sub;

static inline uint8_t qcount(void) { return (uint8_t)(qh - qt); }

bool gc_start(gc_reader_t rd, const char *nm)
{
    if (st == GC_RUN || st == GC_HOLD || st == GC_WAIT) return false;
    reader = rd;
    qh = qt = 0;
    have = false;
    eof = false;
    req_hold = req_resume = req_abort = false;
    memset(&m, 0, sizeof m);
    m.motion = 0;
    m.z = mot_pos(AX_Z);
    m.x = mot_pos(AX_X);
    m.sp_on = sp_running();
    lz = m.z; lx = m.x;
    nline = 0;
    phase_set = false;
    msg[0] = 0;
    strncpy(name, nm ? nm : "", sizeof name - 1);
    st = GC_RUN;
    return true;
}

gcstate_t   gc_state(void)  { return st; }
bool        gc_active(void) { return st == GC_RUN || st == GC_HOLD || st == GC_WAIT; }
uint32_t    gc_line(void)   { return have ? cur.line : nline; }
uint32_t    gc_lines_read(void) { return nline; }
const char *gc_text(void)   { return have ? cur.txt : ""; }
const char *gc_msg(void)    { return msg; }
const char *gc_name(void)   { return name; }
void gc_hold(void)   { req_hold = true; }
void gc_resume(void) { req_resume = true; }
void gc_abort(void)  { req_abort = true; }

static void perr(const char *e)
{
    snprintf(msg, sizeof msg, "Строка %lu: %s", (unsigned long)nline, e);
    st = GC_ERR;
}

/* своё чтение числа: strtof понимает «0X..» как hex, что ломает «G0X10» */
static float num(const char *p, char **end, bool *dot)
{
    float sign = 1, v = 0, fr = 0.1f;
    const char *s = p;
    *dot = false;
    if (*p == '-') { sign = -1; p++; } else if (*p == '+') p++;
    const char *d0 = p;
    while (*p >= '0' && *p <= '9') v = v * 10 + (float)(*p++ - '0');
    if (*p == '.') { *dot = true; p++; while (*p >= '0' && *p <= '9') { v += fr * (float)(*p++ - '0'); fr *= 0.1f; } }
    *end = (char *)((p == d0 || (p == d0 + 1 && *dot)) ? s : p);
    return sign * v;
}

static gblock_t *qpush(uint8_t type, const char *txt)
{
    gblock_t *b = &q[qh % QLEN];
    memset(b, 0, sizeof *b);
    b->type = type;
    b->line = nline;
    strncpy(b->txt, txt, TXTLEN - 1);
    return b;
}
static void qcommit(void) { __asm volatile ("" ::: "memory"); qh++; }

static void mk_move(gblock_t *b, float z1, float x1)
{
    b->z0 = m.z; b->x0 = m.x; b->z1 = z1; b->x1 = x1;
    float dz = z1 - m.z, dx = x1 - m.x;
    b->len = sqrtf(dz * dz + dx * dx);
}

/* разбор одной строки; false — ошибка */
static bool parse_line(char *ln)
{
    char clean[96];
    int n = 0;
    for (char *p = ln; *p && n < (int)sizeof clean - 1; p++) {
        if (*p == ';') break;
        if (*p == '(') { while (*p && *p != ')') p++; if (!*p) break; continue; }
        if (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') continue;
        clean[n++] = (char)toupper((unsigned char)*p);
    }
    clean[n] = 0;
    if (!n || clean[0] == '%') return true;

    char txt[TXTLEN];
    strncpy(txt, ln, TXTLEN - 1); txt[TXTLEN - 1] = 0;
    for (char *p = txt; *p; p++) if (*p == '\r' || *p == '\n') *p = 0;

    bool hz = 0, hx = 0, hi = 0, hk = 0, hr = 0, hp = 0, hs = 0, ht = 0;
    float vz = 0, vx = 0, vi = 0, vk = 0, vr = 0, vp = 0, vs = 0;
    int gs[6], ng = 0, ms_[4], nm = 0, tool = 0;
    bool p_has_dot = false;
    char *p = clean;
    while (*p) {
        char L = *p++;
        if (!isalpha((unsigned char)L)) return perr("синтаксис"), false;
        char *e;
        bool dot;
        float val = num(p, &e, &dot);
        if (e == p) return perr("нет числа"), false;
        p = e;
        switch (L) {
        case 'G': if (ng < 6) gs[ng++] = (int)lroundf(val * 10); break;
        case 'M': if (nm < 4) ms_[nm++] = (int)lroundf(val); break;
        case 'X': hx = 1; vx = val; break;
        case 'Z': hz = 1; vz = val; break;
        case 'I': hi = 1; vi = val; break;
        case 'K': hk = 1; vk = val; break;
        case 'R': hr = 1; vr = val; break;
        case 'P': hp = 1; vp = val; p_has_dot = dot; break;
        case 'F': m.f = val; break;
        case 'S': hs = 1; vs = val; break;
        case 'T': ht = 1; tool = (int)val; break;
        default: break;   /* N, Y и т.п. игнорируем */
        }
    }
    bool dwell = false, home = false, setpos = false;
    for (int i = 0; i < ng; i++) {
        switch (gs[i]) {
        case 0: case 10: case 20: case 30: case 330: m.motion = (uint8_t)(gs[i] / 10); break;
        case 40: dwell = true; break;
        case 200: m.inch = 1; break;
        case 210: m.inch = 0; break;
        case 280: home = true; break;
        case 900: m.inc = 0; break;
        case 910: m.inc = 1; break;
        case 920: setpos = true; break;
        case 940: m.per_rev = 0; break;
        case 950: m.per_rev = 1; break;
        case 180: case 400: case 490: case 540: case 610: case 640: case 70: case 80: break;
        default: return perr("неизвестный G"), false;
        }
    }
    float u = m.inch ? 25.4f : 1.0f;

    /* шпиндель */
    for (int i = 0; i < nm; i++) {
        if (ms_[i] == 3 || ms_[i] == 4) m.sp_on = true;
        if (ms_[i] == 5) m.sp_on = false;
    }
    if (hs) m.s = vs;
    bool sp_cmd = hs;
    for (int i = 0; i < nm; i++) if (ms_[i] == 3 || ms_[i] == 4 || ms_[i] == 5) sp_cmd = true;
    if (sp_cmd) {
        gblock_t *b = qpush(GB_SPINDLE, txt);
        b->sp_on = m.sp_on; b->rpm = m.s;
        qcommit();
    }

    if (dwell) {
        gblock_t *b = qpush(GB_DWELL, txt);
        b->p = hp ? (p_has_dot || vp < 50 ? vp : vp / 1000.0f) : 0;
        qcommit();
        return true;
    }
    if (setpos) {
        if (hz) mot_set_work(AX_Z, vz * u);
        if (hx) mot_set_work(AX_X, vx * u);
        return true;
    }

    float wz = mot_mach_to_work(AX_Z, m.z), wx = mot_mach_to_work(AX_X, m.x);
    if (hz) wz = m.inc ? wz + vz * u : vz * u;
    if (hx) wx = m.inc ? wx + vx * u : vx * u;
    float tz = mot_work_to_mach(AX_Z, wz), tx = mot_work_to_mach(AX_X, wx);

    if (home) {
        gblock_t *b = qpush(GB_RAPID, txt);
        mk_move(b, m.z, mot_work_to_mach(AX_X, 0)); m.x = b->x1; qcommit();
        b = qpush(GB_RAPID, txt);
        mk_move(b, mot_work_to_mach(AX_Z, 0), m.x); m.z = b->z1; qcommit();
        return true;
    }

    if ((hz || hx) && !CFG.x_enabled && fabsf(tx - m.x) > 0.0005f)
        return perr("нет оси X"), false;

    if (hz || hx) {
        float feed = m.per_rev ? m.f * u : m.f * u / 60.0f;
        switch (m.motion) {
        case 0: {
            gblock_t *b = qpush(GB_RAPID, txt);
            mk_move(b, tz, tx);
            qcommit();
            break;
        }
        case 1: {
            if (m.f <= 0) return perr("нет F"), false;
            gblock_t *b = qpush(GB_LINE, txt);
            mk_move(b, tz, tx);
            b->feed = feed; b->per_rev = m.per_rev;
            qcommit();
            break;
        }
        case 2: case 3: {
            if (m.f <= 0) return perr("нет F"), false;
            gblock_t *b = qpush(GB_ARC, txt);
            b->z0 = m.z; b->x0 = m.x; b->z1 = tz; b->x1 = tx;
            float cz, cx;
            if (hr) {
                float r = vr * u, dz = tz - m.z, dx = tx - m.x, d = sqrtf(dz * dz + dx * dx);
                if (d < 1e-6f || fabsf(r) < d / 2 - 1e-4f) return perr("неверный R"), false;
                float h = sqrtf(fmaxf(r * r - d * d / 4, 0));
                /* G2 при r>0 — центр справа от направления движения в осях (Z,X) */
                float sgn = (m.motion == 2) ? -1.0f : 1.0f;
                if (r < 0) sgn = -sgn;
                cz = m.z + dz / 2 - sgn * h * dx / d;
                cx = m.x + dx / 2 + sgn * h * dz / d;
            } else {
                if (!hi && !hk) return perr("нет I/K/R"), false;
                cz = m.z + vk * u;
                cx = m.x + vi * u;
            }
            float r0 = hypotf(m.z - cz, m.x - cx), r1 = hypotf(tz - cz, tx - cx);
            if (fabsf(r0 - r1) > 0.02f + r0 * 0.001f) return perr("дуга: разный радиус"), false;
            float a0 = atan2f(m.x - cx, m.z - cz), a1 = atan2f(tx - cx, tz - cz);
            float da = a1 - a0;
            if (m.motion == 2) { if (da >= -1e-6f) da -= 2 * PI_F; }
            else               { if (da <= 1e-6f)  da += 2 * PI_F; }
            b->cz = cz; b->cx = cx; b->r = r0; b->a0 = a0; b->da = da;
            b->len = fabsf(da) * r0;
            b->feed = feed; b->per_rev = m.per_rev;
            qcommit();
            break;
        }
        case 33: {
            if (!hk || hx) return perr("G33: нужен K, только Z"), false;
            gblock_t *b = qpush(GB_THREAD, txt);
            mk_move(b, tz, m.x);
            b->p = vk * u;
            qcommit();
            break;
        }
        }
        m.z = tz; m.x = tx;
    }

    for (int i = 0; i < nm; i++) {
        if (ms_[i] == 0 || ms_[i] == 1) { qpush(GB_PAUSE, "Пауза (M0)"); qcommit(); }
        if (ms_[i] == 6) {
            char t[TXTLEN]; snprintf(t, sizeof t, "Смените инструмент T%d", tool);
            qpush(GB_PAUSE, t); qcommit();
        }
        if (ms_[i] == 2 || ms_[i] == 30) { qpush(GB_END, txt); qcommit(); eof = true; }
    }
    (void)ht;
    return true;
}

void gc_feed(void)
{
    char ln[96];
    while (st != GC_IDLE && st != GC_DONE && st != GC_ERR && !eof && qcount() < QLEN - 6) {
        int r = reader ? reader(ln, sizeof ln) : -1;
        if (r < 0) { eof = true; qpush(GB_END, ""); qcommit(); break; }
        nline++;
        if (!parse_line(ln)) break;
    }
}

/* ---------------- исполнение (1 кГц) ---------------- */
static float accel_lim(void)
{
    float a = CFG.accel[AX_Z];
    if (CFG.x_enabled && CFG.accel[AX_X] < a) a = CFG.accel[AX_X];
    return a;
}

static float path_vmax(const gblock_t *b)
{
    float vm;
    if (b->type == GB_RAPID) {
        vm = 1e9f;
        float dz = fabsf(b->z1 - b->z0), dx = fabsf(b->x1 - b->x0);
        if (dz > 1e-6f) vm = fminf(vm, CFG.rapid[AX_Z] * b->len / dz);
        if (dx > 1e-6f) vm = fminf(vm, CFG.rapid[AX_X] * b->len / dx);
        if (vm > 1e8f) vm = CFG.rapid[AX_Z];
    } else {
        vm = b->per_rev ? b->feed * fabsf(sp_rpm()) / 60.0f : b->feed;
        float lim = CFG.x_enabled ? fminf(CFG.rapid[AX_Z], CFG.rapid[AX_X]) : CFG.rapid[AX_Z];
        if (vm > lim) vm = lim;
    }
    return vm;
}

static void finish_all(void)
{
    mot_move(AX_Z, lz, CFG.rapid[AX_Z]);
    if (CFG.x_enabled) mot_move(AX_X, lx, CFG.rapid[AX_X]);
}

void gc_tick_1k(void)
{
    if (req_abort) {
        req_abort = false;
        if (gc_active()) { mot_stop_all(); sp_stop(); snprintf(msg, sizeof msg, "Остановлено"); }
        st = GC_IDLE; have = false; qh = qt = 0;
        return;
    }
    if (st != GC_RUN && st != GC_HOLD && st != GC_WAIT) return;
    if (req_hold)   { req_hold = false; if (st == GC_RUN) st = GC_HOLD; }
    if (req_resume) { req_resume = false; if (st == GC_HOLD || st == GC_WAIT) st = GC_RUN; }

    if (!have) {
        if (st == GC_WAIT || st == GC_HOLD) return;
        if (qcount() == 0) return;          /* ждём разборщик */
        cur = q[qt % QLEN];
        qt++;
        have = true;
        s_pos = 0; v = 0; sub = 0; wait_ms = 0;
        zprev = cur.z0; xprev = cur.x0;
    }

    switch (cur.type) {
    case GB_LINE: case GB_RAPID: case GB_ARC: {
        if (cur.len < 1e-5f) { have = false; break; }
        float A = accel_lim(), dt = 0.001f;
        float vm = (st == GC_HOLD) ? 0 : path_vmax(&cur);
        float rem = cur.len - s_pos;
        if (v * v / (2 * A) >= rem) v -= A * dt;
        else if (v < vm) { v += A * dt; if (v > vm) v = vm; }
        else if (v > vm) { v -= A * dt; if (v < vm) v = vm; }
        if (v < 0) v = 0;
        if (v < 0.5f * A * dt && rem > 0 && vm > 0) v = 0.5f * A * dt; /* дойти до конца */
        s_pos += v * dt;
        bool done = s_pos >= cur.len;
        if (done) s_pos = cur.len;
        float z, x;
        if (cur.type == GB_ARC) {
            float a = cur.a0 + cur.da * s_pos / cur.len;
            z = cur.cz + cur.r * cosf(a);
            x = cur.cx + cur.r * sinf(a);
            if (done) { z = cur.z1; x = cur.x1; }
        } else {
            float k = s_pos / cur.len;
            z = cur.z0 + (cur.z1 - cur.z0) * k;
            x = cur.x0 + (cur.x1 - cur.x0) * k;
        }
        mot_plan(AX_Z, z, z - zprev);
        if (CFG.x_enabled) mot_plan(AX_X, x, x - xprev);
        zprev = z; xprev = x; lz = z; lx = x;
        if (done) have = false;
        break;
    }
    case GB_DWELL:
        if (++wait_ms >= (uint32_t)(cur.p * 1000.0f)) have = false;
        break;
    case GB_SPINDLE:
        if (!cur.sp_on) { sp_stop(); have = false; break; }
        if (sub == 0) { if (cur.rpm > 0) sp_set_rpm(cur.rpm); sp_start(); sub = 1; }
        wait_ms++;
        if (fabsf(fabsf(sp_rpm()) - sp_target()) < sp_target() * 0.1f || wait_ms > 5000) have = false;
        break;
    case GB_THREAD: {
        if (sub == 0) { finish_all(); sub = 2; break; }       /* дождаться точного положения */
        if (sub == 2) {
            if (mot_busy(AX_Z) || (CFG.x_enabled && mot_busy(AX_X))) break;
            float rpm = sp_rpm();
            if (fabsf(rpm) < 5) { snprintf(msg, sizeof msg, "G33: шпиндель стоит"); st = GC_ERR; mot_stop_all(); return; }
            uint16_t cpr = sp_cpr();
            int8_t sdir = rpm >= 0 ? 1 : -1;
            int32_t enc = sp_enc();
            if (!phase_set) { phase_ref = enc; phase_set = true; }
            int32_t d = (enc + (int32_t)cpr / 8 - phase_ref) * sdir;
            int32_t k = d >= 0 ? (d + cpr - 1) / cpr : -((-d) / cpr);
            mot_sync(AX_Z, cur.p, cur.z1, phase_ref + k * cpr * sdir, sdir, cpr);
            lz = cur.z1;
            sub = 1;
        } else if (mot_sync_done(AX_Z) && !mot_busy(AX_Z)) {
            have = false;
        }
        break;
    }
    case GB_PAUSE:
        if (sub == 0) { strncpy(msg, cur.txt, sizeof msg - 1); st = GC_WAIT; sub = 1; finish_all(); }
        else if (st == GC_RUN) { msg[0] = 0; have = false; }
        break;
    case GB_END:
        finish_all();
        if (mot_busy(AX_Z) || (CFG.x_enabled && mot_busy(AX_X))) break;
        st = GC_DONE;
        have = false;
        snprintf(msg, sizeof msg, "Программа завершена");
        break;
    }
}
