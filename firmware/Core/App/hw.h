/* Аппаратный слой. Реализация для МК — hw_stm32.c, для ПК-симулятора — sim/sim_hw.c */
#ifndef HW_H
#define HW_H
#include "app_config.h"

/* биты входов (1 = нажато) */
#define IN_START   (1u<<0)
#define IN_JL      (1u<<1)
#define IN_JR      (1u<<2)
#define IN_JU      (1u<<3)
#define IN_JD      (1u<<4)
#define IN_JB      (1u<<5)

void     hw_init(void);              /* вызвать после MX_..._Init() */
void     hw_start_isr(void);         /* запуск TIM5 (шаги) и TIM9 (1 кГц) */

int32_t  hw_enc_count(void);         /* сырой счётчик энкодера (x4), 32 бит */
void     hw_step(uint8_t ax, bool level);
void     hw_dir(uint8_t ax, bool level);
void     hw_drv_enable(bool en);

uint32_t hw_inputs_raw(void);        /* без антидребезга */
uint16_t hw_adc(uint8_t ch);         /* 0..4095: 0 — твист, 1 — ручка оборотов, 2 — джойстик X, 3 — джойстик Y */
void     hw_pwm_spindle(uint16_t permille); /* 0..1000 */
void     hw_run(bool on);
void     hw_led(bool on);

/* LCD SPI2 */
void     hw_lcd_cmd(uint8_t cmd, const uint8_t *data, int n);
void     hw_lcd_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1);
void     hw_lcd_dma(const uint16_t *px, uint32_t n);  /* асинхронно */
void     hw_lcd_wait(void);

/* SPI-флеш W25Q64 на SPI1 */
void     hw_fl_cs(bool active);
uint8_t  hw_fl_xfer(uint8_t b);

/* Тач FT6336U (сырые координаты контроллера) */
bool     hw_touch_read(uint16_t *x, uint16_t *y);

uint32_t hw_irq_save(void);         /* запрет прерываний (коротко!) */
void     hw_irq_restore(uint32_t s);
uint32_t hw_ms(void);
void     hw_delay_ms(uint32_t ms);
void     hw_reset(void);

/* вызываются из прерываний */
void     motion_step_isr(void);      /* 50 кГц */
void     app_tick_1khz(void);        /* 1 кГц */

#endif
