#include <string.h>
#include <stddef.h>
#include "config.h"
#include "w25q.h"
#include "hw.h"

#define CFG_MAGIC    0x43534C45UL   /* 'ELSC' */
#define CFG_VERSION  1

config_t g_cfg;
static uint32_t save_at;

uint32_t crc32_update(uint32_t crc, const void *data, uint32_t len)
{
    static const uint32_t t[16] = {
        0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
        0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C, 0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C };
    const uint8_t *p = data;
    crc = ~crc;
    while (len--) {
        crc = t[(crc ^ *p) & 0x0F] ^ (crc >> 4);
        crc = t[(crc ^ (*p >> 4)) & 0x0F] ^ (crc >> 4);
        p++;
    }
    return ~crc;
}

static void mat(int i, const char *n, uint16_t vc, uint16_t fr, uint16_t ff)
{
    material_t *m = &g_cfg.mat[i];
    memset(m, 0, sizeof(*m));
    strncpy(m->name, n, NAME_LEN - 1);
    m->vc = vc; m->f_rough = fr; m->f_fin = ff;
}

static op_t *op(int i, const char *n, uint8_t type, int8_t m, uint16_t usage)
{
    op_t *o = &g_cfg.op[i];
    memset(o, 0, sizeof(*o));
    strncpy(o->name, n, NAME_LEN - 1);
    o->type = type; o->mat = m; o->usage = usage; o->starts = 1;
    return o;
}

void cfg_defaults_settings(void)
{
    settings_t *s = &g_cfg.s;
    memset(s, 0, sizeof(*s));
    s->lead[AX_Z] = 1.5f;   s->lead[AX_X] = 5.0f;     /* WM210V: винт 1.5 мм; модуль X: ШВП 1605 */
    s->motor_steps[AX_Z] = 1600; s->motor_steps[AX_X] = 1600;
    s->gear_mot[AX_Z] = 1;  s->gear_screw[AX_Z] = 1;
    s->gear_mot[AX_X] = 1;  s->gear_screw[AX_X] = 1;
    s->rapid[AX_Z] = 15;    s->rapid[AX_X] = 10;
    s->accel[AX_Z] = 300;   s->accel[AX_X] = 300;
    s->backlash[AX_Z] = 0.2f; s->backlash[AX_X] = 0.05f;
    s->en_level = 1;
    s->jog_feed = 300;
    s->enc_ppr = 1000;
    s->rpm_pi = 1;
    s->rpm_min = 50; s->rpm_max = 2500;
    s->pwm_min = 20; s->pwm_max = 1000;
    s->kp = 0.15f; s->ki = 0.6f;
    s->diameter = 20;
    s->thread_rpm = 200;
    s->touch_swap = 1; s->touch_inv_x = 0; s->touch_inv_y = 1;
    s->lcd_rot = 0; s->lcd_bgr = 1; s->lcd_inv = 1;
    s->x_diam = 1;
    s->joy_dead = 8;
}

void cfg_defaults(void)
{
    memset(&g_cfg, 0, sizeof(g_cfg));
    cfg_defaults_settings();

    /* Стартовые режимы для твёрдосплавного резца на лёгком станке. Правятся в materials.csv */
    int n = 0;
    mat(n++, "Сталь Ст3, 20",       100, 120, 60);
    mat(n++, "Сталь 45",             80, 100, 50);
    mat(n++, "Сталь 40Х",            60,  80, 40);
    mat(n++, "Нержавейка 12Х18Н10Т", 50,  80, 40);
    mat(n++, "Инстр. сталь (отож.)", 45,  70, 40);
    mat(n++, "Чугун СЧ20",           70, 120, 60);
    mat(n++, "Алюминий Д16Т",       250, 150, 80);
    mat(n++, "Алюминий АМг, АД31",  200, 150, 80);
    mat(n++, "Латунь ЛС59",         160, 120, 60);
    mat(n++, "Бронза",              100, 100, 50);
    mat(n++, "Медь М1",             150,  80, 40);
    mat(n++, "Медь коллектора",     120,  50, 25);
    mat(n++, "Капролон",            150, 150, 80);
    mat(n++, "Фторопласт",          120, 150, 80);
    mat(n++, "Текстолит",           100, 100, 50);
    mat(n++, "Оргстекло",           120, 100, 50);
    g_cfg.nmat = (uint8_t)n;

    n = 0;
    op_t *o;
    op(n++, "Точение", OPT_TURN, 1, 40);
    o = op(n++, "Резьба метрическая", OPT_THREAD, 1, 30); o->ask_pitch = 1; o->pitch = 1500;
    o = op(n++, "Проточка коллектора", OPT_PASS, 11, 20); o->axis = AX_Z; o->p_start = 0; o->p_end = -20;
    o = op(n++, "Обрезка лобовин", OPT_PASS, 10, 15); o->axis = AX_X; o->rpm = 300; o->feed = 30;
    o->p_start = 0; o->p_end = -5;
    o = op(n++, "Резьба дюймовая", OPT_THREAD, 1, 5); o->ask_pitch = 1; o->inch = 1; o->pitch = 2000;
    o = op(n++, "Резьба M6×1", OPT_THREAD, 1, 0); o->pitch = 1000;
    o = op(n++, "Резьба M8×1.25", OPT_THREAD, 1, 0); o->pitch = 1250;
    o = op(n++, "Резьба M10×1.5", OPT_THREAD, 1, 0); o->pitch = 1500;
    o = op(n++, "Торцовка", OPT_PASS, 1, 3); o->axis = AX_X; o->p_start = 0; o->p_end = -10;
    g_cfg.nop = (uint8_t)n;
}

static uint32_t cfg_crc(const config_t *c)
{
    return crc32_update(0, c, offsetof(config_t, crc));
}

static bool slot_ok(uint32_t addr, config_t *c)
{
    w25_read(addr, c, sizeof(*c));
    return c->magic == CFG_MAGIC && c->version == CFG_VERSION &&
           c->size == sizeof(config_t) && c->crc == cfg_crc(c);
}

static config_t tmp;
static uint8_t cur_slot;

bool cfg_load(void)
{
    bool a = slot_ok(FLASH_CFG_A, &tmp);
    uint32_t seq_a = a ? tmp.seq : 0;
    if (a) g_cfg = tmp;
    bool b = slot_ok(FLASH_CFG_B, &tmp);
    if (b && (!a || tmp.seq > seq_a)) { g_cfg = tmp; cur_slot = 1; return true; }
    if (a) { cur_slot = 0; return true; }
    cfg_defaults();
    cur_slot = 1;
    return false;
}

void cfg_save(void)
{
    g_cfg.magic = CFG_MAGIC;
    g_cfg.version = CFG_VERSION;
    g_cfg.size = sizeof(config_t);
    g_cfg.seq++;
    g_cfg.crc = cfg_crc(&g_cfg);
    cur_slot ^= 1;
    uint32_t a = cur_slot ? FLASH_CFG_B : FLASH_CFG_A;
    for (uint32_t o = 0; o < FLASH_CFG_SIZE; o += 4096) w25_erase4k(a + o);
    w25_write(a, &g_cfg, sizeof(g_cfg));
    save_at = 0;
}

void cfg_save_later(void) { save_at = hw_ms() + 3000; if (!save_at) save_at = 1; }

void cfg_poll(void)
{
    if (save_at && (int32_t)(hw_ms() - save_at) >= 0) cfg_save();
}

/* ---------- таблица параметров ---------- */
#define P(k, l, t, f, mn, mx, d) { k, l, t, offsetof(settings_t, f), mn, mx, d }
const param_desc_t g_params[] = {
    P("z_lead",        "Z: шаг винта, мм",            PT_F,   lead[AX_Z],        0.1f, 20, 3),
    P("z_steps",       "Z: имп/об мотора",            PT_F,   motor_steps[AX_Z], 200, 51200, 0),
    P("z_gear_motor",  "Z: зубья на моторе",          PT_F,   gear_mot[AX_Z],    1, 200, 0),
    P("z_gear_screw",  "Z: зубья на винте",           PT_F,   gear_screw[AX_Z],  1, 200, 0),
    P("z_rapid",       "Z: ускоренное, мм/с",         PT_F,   rapid[AX_Z],       1, 100, 1),
    P("z_accel",       "Z: ускорение, мм/с²",         PT_F,   accel[AX_Z],       10, 5000, 0),
    P("z_backlash",    "Z: выборка люфта, мм",        PT_F,   backlash[AX_Z],    0, 2, 2),
    P("z_invert",      "Z: инверсия направления",     PT_BOOL, inv[AX_Z],        0, 1, 0),
    P("x_enabled",     "Ось X установлена",           PT_BOOL, x_enabled,        0, 1, 0),
    P("x_lead",        "X: шаг винта, мм",            PT_F,   lead[AX_X],        0.1f, 20, 3),
    P("x_steps",       "X: имп/об мотора",            PT_F,   motor_steps[AX_X], 200, 51200, 0),
    P("x_gear_motor",  "X: зубья на моторе",          PT_F,   gear_mot[AX_X],    1, 200, 0),
    P("x_gear_screw",  "X: зубья на винте",           PT_F,   gear_screw[AX_X],  1, 200, 0),
    P("x_rapid",       "X: ускоренное, мм/с",         PT_F,   rapid[AX_X],       1, 100, 1),
    P("x_accel",       "X: ускорение, мм/с²",         PT_F,   accel[AX_X],       10, 5000, 0),
    P("x_backlash",    "X: выборка люфта, мм",        PT_F,   backlash[AX_X],    0, 2, 2),
    P("x_invert",      "X: инверсия направления",     PT_BOOL, inv[AX_X],        0, 1, 0),
    P("x_diameter",    "G-code: X в диаметрах",       PT_BOOL, x_diam,           0, 1, 0),
    P("en_level",      "Уровень EN «работа»",         PT_U8,  en_level,          0, 1, 0),
    P("jog_feed",      "Джойстик без вращ., мм/мин",  PT_F,   jog_feed,          10, 3000, 0),
    P("joy_inv_z",     "Джойстик Z: инверсия",        PT_BOOL, joy_inv_z,        0, 1, 0),
    P("joy_inv_x",     "Джойстик X: инверсия",        PT_BOOL, joy_inv_x,        0, 1, 0),
    P("joy_dead",      "Джойстик: мёртвая зона, %",   PT_U8,  joy_dead,          2, 30, 0),
    P("enc_ppr",       "Энкодер, имп/об",             PT_U16, enc_ppr,           100, 10000, 0),
    P("enc_invert",    "Энкодер: инверсия",           PT_BOOL, enc_inv,          0, 1, 0),
    P("rpm_min",       "Обороты мин",                 PT_U16, rpm_min,           0, 5000, 0),
    P("rpm_max",       "Обороты макс",                PT_U16, rpm_max,           100, 5000, 0),
    P("pwm_min",       "ШИМ на мин. оборотах, ‰",     PT_U16, pwm_min,           0, 1000, 0),
    P("pwm_max",       "ШИМ на макс. оборотах, ‰",    PT_U16, pwm_max,           0, 1000, 0),
    P("rpm_pi",        "Стабилизация оборотов",       PT_BOOL, rpm_pi,           0, 1, 0),
    P("rpm_kp",        "Стабилизация: Kp",            PT_F,   kp,                0, 10, 3),
    P("rpm_ki",        "Стабилизация: Ki",            PT_F,   ki,                0, 50, 3),
    P("diameter",      "Ø заготовки по умолч., мм",   PT_F,   diameter,          1, 300, 1),
    P("thread_rpm",    "Обороты резьбы по умолч.",    PT_F,   thread_rpm,        20, 2000, 0),
    P("touch_swap",    "Тач: поменять X/Y",           PT_BOOL, touch_swap,       0, 1, 0),
    P("touch_inv_x",   "Тач: инверсия X",             PT_BOOL, touch_inv_x,      0, 1, 0),
    P("touch_inv_y",   "Тач: инверсия Y",             PT_BOOL, touch_inv_y,      0, 1, 0),
    P("lcd_rotate",    "Экран: ориентация (0-3)",     PT_U8,  lcd_rot,           0, 3, 0),
    P("lcd_bgr",       "Экран: порядок BGR",          PT_BOOL, lcd_bgr,          0, 1, 0),
    P("lcd_invert",    "Экран: инверсия (IPS)",       PT_BOOL, lcd_inv,          0, 1, 0),
};
const int g_nparams = sizeof(g_params) / sizeof(g_params[0]);

float param_get(const param_desc_t *p)
{
    uint8_t *b = (uint8_t *)&g_cfg.s + p->off;
    switch (p->type) {
    case PT_F:   { float f; memcpy(&f, b, 4); return f; }
    case PT_U16: { uint16_t u; memcpy(&u, b, 2); return u; }
    default:     return *b;
    }
}

void param_set(const param_desc_t *p, float v)
{
    if (v < p->min) v = p->min;
    if (v > p->max) v = p->max;
    uint8_t *b = (uint8_t *)&g_cfg.s + p->off;
    switch (p->type) {
    case PT_F:   memcpy(b, &v, 4); break;
    case PT_U16: { uint16_t u = (uint16_t)(v + 0.5f); memcpy(b, &u, 2); } break;
    default:     *b = (uint8_t)(v + 0.5f); break;
    }
}
