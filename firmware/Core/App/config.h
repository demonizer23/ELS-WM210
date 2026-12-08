/* Настройки станка, каталог материалов и операций. Хранятся во внешней W25Q64. */
#ifndef CONFIG_H
#define CONFIG_H
#include "app_config.h"

#define MAX_MAT   32
#define MAX_OP    24
#define NAME_LEN  48      /* байт UTF-8 (кириллица — 2 байта на букву) */

typedef struct {
    float    lead[AX_NUM];        /* шаг винта, мм/об */
    float    motor_steps[AX_NUM]; /* имп/об мотора (как задано на драйвере) */
    float    gear_mot[AX_NUM];    /* зубья на моторе */
    float    gear_screw[AX_NUM];  /* зубья на винте */
    float    rapid[AX_NUM];       /* ускоренное, мм/с */
    float    accel[AX_NUM];       /* ускорение, мм/с2 */
    float    backlash[AX_NUM];    /* выборка люфта при возврате, мм */
    uint8_t  inv[AX_NUM];         /* инверсия DIR */
    uint8_t  x_enabled;           /* установлен модуль поперечной подачи */
    uint8_t  en_level;            /* уровень EN, при котором драйвер работает */
    float    jog_feed;            /* подача джойстиком без вращения, мм/мин */
    uint16_t enc_ppr;             /* импульсов энкодера на оборот (x4 внутри) */
    uint8_t  enc_inv;             /* инверсия энкодера (прямое вращение = +) */
    uint8_t  rpm_pi;              /* стабилизация оборотов по энкодеру */
    uint16_t rpm_min, rpm_max;
    uint16_t pwm_min, pwm_max;    /* ШИМ (0..1000) на rpm_min и rpm_max */
    float    kp, ki;              /* ПИ-регулятор оборотов */
    float    diameter;            /* Ø заготовки по умолчанию, мм */
    float    thread_rpm;          /* обороты для резьбы по умолчанию */
    uint8_t  touch_swap, touch_inv_x, touch_inv_y;
    uint8_t  lcd_rot, lcd_bgr, lcd_inv;
    uint8_t  x_diam;              /* G-code: X в диаметрах */
    uint8_t  joy_inv_z, joy_inv_x;
    uint8_t  joy_dead;            /* мёртвая зона джойстика, % */
} settings_t;

typedef struct {
    char     name[NAME_LEN];      /* UTF-8 */
    uint16_t vc;                  /* скорость резания, м/мин (0 — фикс. обороты) */
    uint16_t rpm;                 /* фиксированные обороты, если vc=0 */
    uint16_t f_rough;             /* подача черновая, мкм/об */
    uint16_t f_fin;               /* подача чистовая, мкм/об */
} material_t;

enum { OPT_TURN = 0, OPT_THREAD = 1, OPT_PASS = 2 };

typedef struct {
    char     name[NAME_LEN];
    uint8_t  type;
    int8_t   mat;                 /* индекс материала или -1 */
    uint8_t  axis;                /* ось прохода (AX_Z / AX_X) */
    uint8_t  starts;              /* число заходов резьбы */
    uint8_t  inch;                /* шаг задан в TPI */
    uint8_t  ask_pitch;           /* выбрать шаг из таблицы при входе */
    uint16_t rpm;                 /* 0 — от материала */
    uint16_t feed;                /* мкм/об, 0 — от материала */
    uint16_t pitch;               /* мкм или TPI*100 */
    uint16_t infeed;              /* врезание за проход (ось X), мкм */
    uint16_t depth;               /* полная глубина (ось X), мкм */
    uint16_t usage;               /* счётчик вызовов -> 4 кнопки на главном */
    float    p_start, p_end;      /* пределы прохода, мм (в координатах DRO) */
} op_t;

typedef struct {
    uint32_t   magic;
    uint16_t   version;
    uint16_t   size;
    uint32_t   seq;
    settings_t s;
    uint8_t    nmat, nop;
    material_t mat[MAX_MAT];
    op_t       op[MAX_OP];
    uint32_t   crc;
} config_t;

extern config_t g_cfg;
#define CFG (g_cfg.s)

void  cfg_defaults(void);
void  cfg_defaults_settings(void);
bool  cfg_load(void);
void  cfg_save(void);              /* немедленно */
void  cfg_save_later(void);        /* отложенно (через 3 с) */
void  cfg_poll(void);              /* из главного цикла */
uint32_t crc32_update(uint32_t crc, const void *data, uint32_t len);

/* описание параметров для экрана настроек и settings.ini */
typedef enum { PT_F, PT_U16, PT_U8, PT_BOOL } ptype_t;
typedef struct {
    const char *key;      /* ключ в settings.ini */
    const char *label;    /* подпись на экране */
    ptype_t     type;
    uint16_t    off;      /* смещение в settings_t */
    float       min, max;
    uint8_t     dec;      /* знаков после запятой */
} param_desc_t;
extern const param_desc_t g_params[];
extern const int g_nparams;
float param_get(const param_desc_t *p);
void  param_set(const param_desc_t *p, float v);

#endif
