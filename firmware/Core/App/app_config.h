/*
 * ELS WM210 — электронная гитара для токарного станка
 * Плата: WeAct Blackpill STM32F411CEU6 + W25Q64 (8 МБ)
 * Дисплей: 3.5" IPS 480x320 ST7796U (SPI) + тач FT6336U (I2C)
 *
 * Распиновка (кнопки — на GND, внутренняя подтяжка; потенциометры джойстика 10 кОм: края 3.3 В / GND)
 *
 *  PA0  ADC1_IN0 — джойстик, твист (коррекция подачи 0..200 %)  (кнопку KEY на плате не нажимать)
 *  PA1  ADC1_IN1 — потенциометр скорости (0..3.3 В)
 *  PA2  ADC1_IN2 — джойстик X (ось Z)
 *  PA3  ADC1_IN3 — джойстик Y (ось X)
 *  PA4  W25Q64 CS     (SPI1, разведено на плате Blackpill)
 *  PA5  W25Q64 SCK
 *  PA6  W25Q64 MISO
 *  PA7  W25Q64 MOSI
 *  PA8  TIM1_CH1 ШИМ задания оборотов (20 кГц -> RC -> ОУ -> вход платы шпинделя)
 *  PA9  START/STOP шпинделя
 *  PA10 EN драйверов (общий для Z и X)
 *  PA11 USB D-  (USB Host, флешка)
 *  PA12 USB D+
 *  PA13 SWDIO, PA14 SWCLK
 *  PA15 TIM2_CH1 энкодер A
 *  PB0  Z STEP
 *  PB1  Z DIR
 *  PB2  (BOOT1 — не используем)
 *  PB3  TIM2_CH2 энкодер B
 *  PB4  свободен
 *  PB5  Кнопка джойстика (подтверждение)
 *  PB6  X STEP
 *  PB7  X DIR
 *  PB8  I2C1 SCL (FT6336U)
 *  PB9  I2C1 SDA
 *  PB10 RUN шпинделя (через транзистор/оптрон/реле)
 *  PB12 LCD CS
 *  PB13 LCD SCK  (SPI2)
 *  PB14 LCD DC
 *  PB15 LCD MOSI (SPI2)
 *  PC13 светодиод на плате (статус)
 *  LCD RST и CTP RST — на NRST платы (сбрасываются вместе с МК)
 */
#ifndef APP_CONFIG_H
#define APP_CONFIG_H

#include <stdint.h>
#include <stdbool.h>

#define FW_VERSION_STR      "1.0"

/* ---- такты ---- */
#define SYSCLK_HZ           96000000UL   /* HSE 25 МГц -> PLL 96 МГц (48 МГц для USB) */
#define STEP_ISR_HZ         50000UL      /* генератор шагов */
#define PLAN_ISR_HZ         1000UL       /* планировщик/циклы */
#define TICKS_PER_MS        (STEP_ISR_HZ / PLAN_ISR_HZ)

/* ---- экран ---- */
#define LCD_W               480
#define LCD_H               320

/* ---- оси ---- */
#define AX_Z                0
#define AX_X                1
#define AX_NUM              2

/* ---- W25Q64 карта памяти ---- */
#define FLASH_CFG_A         0x000000UL   /* конфигурация, 2 слота по 8 КБ */
#define FLASH_CFG_B         0x002000UL
#define FLASH_CFG_SIZE      0x002000UL
#define FLASH_FW_HDR        0x100000UL   /* заголовок образа прошивки */
#define FLASH_FW_IMG        0x110000UL   /* образ прошивки (выровнен на 64 КБ) */
#define FW_MAGIC            0x464C5345UL /* 'ELSF' */
#define FW_STATE_PENDING    0x5A5A5A5AUL
#define FW_STATE_DONE       0x00000000UL
#define APP_ADDR            0x08004000UL /* приложение после 16 КБ загрузчика */
#define APP_MAX_SIZE        (512UL*1024UL - 16UL*1024UL)

/* ---- файлы на флешке ---- */
#define USB_FW_FILE         "ELS_FW.BIN"
#define USB_MAT_FILE        "materials.csv"   /* в FatFs нужно включить LFN */
#define USB_OPS_FILE        "operations.csv"
#define USB_SET_FILE        "settings.ini"

#endif
