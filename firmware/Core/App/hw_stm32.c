/* Аппаратный слой STM32F411 (регистры). В CubeMX эти периферии НЕ включать:
 * TIM1, TIM2, TIM5, TIM9, SPI1, SPI2, ADC1, DMA1 — ими управляет этот файл. */
#include "main.h"
#include "hw.h"

extern I2C_HandleTypeDef hi2c1;

#define FT6336_ADDR  (0x38u << 1)

static void pin_cfg(GPIO_TypeDef *p, uint32_t pin, uint32_t mode, uint32_t af, uint32_t pupd)
{
    p->MODER   = (p->MODER   & ~(3u << (pin * 2))) | (mode << (pin * 2));
    p->OTYPER &= ~(1u << pin);
    p->OSPEEDR = (p->OSPEEDR & ~(3u << (pin * 2))) | (3u << (pin * 2));
    p->PUPDR   = (p->PUPDR   & ~(3u << (pin * 2))) | (pupd << (pin * 2));
    if (mode == 2) {
        uint32_t i = pin >> 3, s = (pin & 7) * 4;
        p->AFR[i] = (p->AFR[i] & ~(0xFu << s)) | (af << s);
    }
}
#define M_IN 0
#define M_OUT 1
#define M_AF 2
#define M_AN 3
#define PU 1

void hw_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_GPIOBEN | RCC_AHB1ENR_GPIOCEN | RCC_AHB1ENR_DMA1EN;
    RCC->APB1ENR |= RCC_APB1ENR_TIM2EN | RCC_APB1ENR_TIM5EN | RCC_APB1ENR_SPI2EN;
    RCC->APB2ENR |= RCC_APB2ENR_TIM1EN | RCC_APB2ENR_TIM9EN | RCC_APB2ENR_ADC1EN | RCC_APB2ENR_SPI1EN;
    __DSB();

    /* входы с подтяжкой */
    pin_cfg(GPIOA, 9, M_IN, 0, PU);   /* START */
    pin_cfg(GPIOB, 5, M_IN, 0, PU);   /* кнопка джойстика */

    /* выходы */
    GPIOB->BSRR = (1u << (0 + 16)) | (1u << (1 + 16)) | (1u << (6 + 16)) | (1u << (7 + 16)) | (1u << (10 + 16));
    pin_cfg(GPIOB, 0, M_OUT, 0, 0);   /* Z STEP */
    pin_cfg(GPIOB, 1, M_OUT, 0, 0);   /* Z DIR */
    pin_cfg(GPIOB, 6, M_OUT, 0, 0);   /* X STEP */
    pin_cfg(GPIOB, 7, M_OUT, 0, 0);   /* X DIR */
    pin_cfg(GPIOB, 10, M_OUT, 0, 0);  /* RUN */
    pin_cfg(GPIOA, 10, M_OUT, 0, 0);  /* EN */
    GPIOC->BSRR = 1u << 13;
    pin_cfg(GPIOC, 13, M_OUT, 0, 0);  /* LED (активный 0) */

    /* ---- энкодер TIM2 (PA15/PB3, AF1), режим x4 ---- */
    pin_cfg(GPIOA, 15, M_AF, 1, PU);
    pin_cfg(GPIOB, 3, M_AF, 1, PU);
    TIM2->CR1 = 0;
    TIM2->SMCR = 3;                                   /* encoder mode 3 */
    TIM2->CCMR1 = (1u << 0) | (1u << 8) | (8u << 4) | (8u << 12); /* CC1S=CC2S=TI, фильтр fDTS/8 N=6 */
    TIM2->CCER = 0;
    TIM2->ARR = 0xFFFFFFFFu;
    TIM2->CNT = 0;
    TIM2->CR1 = TIM_CR1_CEN;

    /* ---- ШИМ шпинделя TIM1_CH1 PA8, 20 кГц ---- */
    pin_cfg(GPIOA, 8, M_AF, 1, 0);
    TIM1->PSC = 0;
    TIM1->ARR = SYSCLK_HZ / 20000u - 1u;
    TIM1->CCR1 = 0;
    TIM1->CCMR1 = (6u << 4) | TIM_CCMR1_OC1PE;
    TIM1->CCER = TIM_CCER_CC1E;
    TIM1->BDTR = TIM_BDTR_MOE;
    TIM1->EGR = TIM_EGR_UG;
    TIM1->CR1 = TIM_CR1_ARPE | TIM_CR1_CEN;

    /* ---- ADC1: PA0 твист, PA1 ручка, PA2 джойстик X, PA3 джойстик Y ---- */
    pin_cfg(GPIOA, 0, M_AN, 0, 0);
    pin_cfg(GPIOA, 1, M_AN, 0, 0);
    pin_cfg(GPIOA, 2, M_AN, 0, 0);
    pin_cfg(GPIOA, 3, M_AN, 0, 0);
    ADC1_COMMON->CCR = (ADC1_COMMON->CCR & ~ADC_CCR_ADCPRE) | ADC_CCR_ADCPRE_0;  /* /4 */
    ADC1->CR1 = 0;
    ADC1->SMPR2 = (4u << 0) | (4u << 3) | (4u << 6) | (4u << 9);  /* каналы 0..3: 84 цикла */
    ADC1->SQR1 = 0;
    ADC1->CR2 = ADC_CR2_ADON;

    /* ---- SPI1 флеш (PA4 CS, PA5..7), 24 МГц ---- */
    GPIOA->BSRR = 1u << 4;
    pin_cfg(GPIOA, 4, M_OUT, 0, 0);
    pin_cfg(GPIOA, 5, M_AF, 5, 0);
    pin_cfg(GPIOA, 6, M_AF, 5, PU);
    pin_cfg(GPIOA, 7, M_AF, 5, 0);
    SPI1->CR1 = SPI_CR1_MSTR | SPI_CR1_BR_0 | SPI_CR1_SSM | SPI_CR1_SSI;
    SPI1->CR1 |= SPI_CR1_SPE;

    /* ---- SPI2 дисплей (PB12 CS, PB13 SCK, PB14 DC, PB15 MOSI), 24 МГц, только передача ---- */
    GPIOB->BSRR = (1u << 12) | (1u << 14);
    pin_cfg(GPIOB, 12, M_OUT, 0, 0);
    pin_cfg(GPIOB, 14, M_OUT, 0, 0);
    pin_cfg(GPIOB, 13, M_AF, 5, 0);
    pin_cfg(GPIOB, 15, M_AF, 5, 0);
    SPI2->CR1 = SPI_CR1_BIDIMODE | SPI_CR1_BIDIOE | SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI;
    SPI2->CR1 |= SPI_CR1_SPE;

    /* приоритеты: шаги выше всех, USB ниже */
    NVIC_SetPriority(OTG_FS_IRQn, 6);
}

void hw_start_isr(void)
{
    TIM5->PSC = 0;
    TIM5->ARR = SYSCLK_HZ / STEP_ISR_HZ - 1u;
    TIM5->DIER = TIM_DIER_UIE;
    TIM5->CR1 = TIM_CR1_CEN;
    NVIC_SetPriority(TIM5_IRQn, 0);
    NVIC_EnableIRQ(TIM5_IRQn);

    TIM9->PSC = SYSCLK_HZ / 1000000u - 1u;
    TIM9->ARR = 1000000u / PLAN_ISR_HZ - 1u;
    TIM9->DIER = TIM_DIER_UIE;
    TIM9->CR1 = TIM_CR1_CEN;
    NVIC_SetPriority(TIM1_BRK_TIM9_IRQn, 2);
    NVIC_EnableIRQ(TIM1_BRK_TIM9_IRQn);
}

void TIM5_IRQHandler(void)
{
    TIM5->SR = ~TIM_SR_UIF;
    motion_step_isr();
}

void TIM1_BRK_TIM9_IRQHandler(void)
{
    TIM9->SR = ~TIM_SR_UIF;
    app_tick_1khz();
}

int32_t hw_enc_count(void) { return (int32_t)TIM2->CNT; }

void hw_step(uint8_t ax, bool level)
{
    uint32_t pin = ax ? 6u : 0u;
    GPIOB->BSRR = level ? (1u << pin) : (1u << (pin + 16));
}

void hw_dir(uint8_t ax, bool level)
{
    uint32_t pin = ax ? 7u : 1u;
    GPIOB->BSRR = level ? (1u << pin) : (1u << (pin + 16));
}

void hw_drv_enable(bool level) { GPIOA->BSRR = level ? (1u << 10) : (1u << 26); }
void hw_run(bool on)           { GPIOB->BSRR = on ? (1u << 10) : (1u << 26); }
void hw_led(bool on)           { GPIOC->BSRR = on ? (1u << 29) : (1u << 13); }

uint32_t hw_inputs_raw(void)
{
    uint32_t a = ~GPIOA->IDR, b = ~GPIOB->IDR, r = 0;
    if (a & (1u << 9))  r |= IN_START;
    if (b & (1u << 5))  r |= IN_JB;
    return r;
}

uint16_t hw_adc(uint8_t ch)
{
    ADC1->SQR3 = ch;
    ADC1->SR = 0;
    ADC1->CR2 |= ADC_CR2_SWSTART;
    uint32_t t = 100000;
    while (!(ADC1->SR & ADC_SR_EOC) && --t) {}
    return (uint16_t)(ADC1->DR & 0x0FFF);
}

void hw_pwm_spindle(uint16_t permille)
{
    if (permille > 1000) permille = 1000;
    TIM1->CCR1 = (uint32_t)(TIM1->ARR + 1u) * permille / 1000u;
}

/* ---------------- LCD ---------------- */
static volatile bool lcd_dma_busy;

static inline void spi2_idle(void)
{
    while (!(SPI2->SR & SPI_SR_TXE)) {}
    while (SPI2->SR & SPI_SR_BSY) {}
}
static inline void spi2_byte(uint8_t b)
{
    while (!(SPI2->SR & SPI_SR_TXE)) {}
    *(volatile uint8_t *)&SPI2->DR = b;
}
#define LCD_CS_L()  (GPIOB->BSRR = 1u << (12 + 16))
#define LCD_CS_H()  (GPIOB->BSRR = 1u << 12)
#define LCD_DC_L()  (GPIOB->BSRR = 1u << (14 + 16))
#define LCD_DC_H()  (GPIOB->BSRR = 1u << 14)

static void lcd_cmd_nocs(uint8_t cmd, const uint8_t *d, int n)
{
    spi2_idle();
    LCD_DC_L();
    spi2_byte(cmd);
    spi2_idle();
    LCD_DC_H();
    for (int i = 0; i < n; i++) spi2_byte(d[i]);
    spi2_idle();
}

void hw_lcd_cmd(uint8_t cmd, const uint8_t *data, int n)
{
    hw_lcd_wait();
    LCD_CS_L();
    lcd_cmd_nocs(cmd, data, n);
    LCD_CS_H();
}

void hw_lcd_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
    uint8_t c[4] = { x0 >> 8, x0 & 0xFF, x1 >> 8, x1 & 0xFF };
    uint8_t r[4] = { y0 >> 8, y0 & 0xFF, y1 >> 8, y1 & 0xFF };
    hw_lcd_wait();
    LCD_CS_L();
    lcd_cmd_nocs(0x2A, c, 4);
    lcd_cmd_nocs(0x2B, r, 4);
    lcd_cmd_nocs(0x2C, 0, 0);
    /* CS остаётся низким до конца DMA */
}

void hw_lcd_dma(const uint16_t *px, uint32_t n)
{
    spi2_idle();
    SPI2->CR1 &= ~SPI_CR1_SPE;
    SPI2->CR1 |= SPI_CR1_DFF;
    SPI2->CR1 |= SPI_CR1_SPE;
    DMA1_Stream4->CR = 0;
    while (DMA1_Stream4->CR & DMA_SxCR_EN) {}
    DMA1->HIFCR = 0x3Du;
    DMA1_Stream4->PAR = (uint32_t)&SPI2->DR;
    DMA1_Stream4->M0AR = (uint32_t)px;
    DMA1_Stream4->NDTR = n;
    DMA1_Stream4->FCR = 0;
    DMA1_Stream4->CR = (0u << 25) | DMA_SxCR_MSIZE_0 | DMA_SxCR_PSIZE_0 | DMA_SxCR_MINC |
                       DMA_SxCR_DIR_0 | DMA_SxCR_PL_1;
    lcd_dma_busy = true;
    SPI2->CR2 |= SPI_CR2_TXDMAEN;
    DMA1_Stream4->CR |= DMA_SxCR_EN;
}

void hw_lcd_wait(void)
{
    if (!lcd_dma_busy) return;
    while (!(DMA1->HISR & DMA_HISR_TCIF4)) {}
    spi2_idle();
    SPI2->CR2 &= ~SPI_CR2_TXDMAEN;
    DMA1_Stream4->CR = 0;
    LCD_CS_H();
    SPI2->CR1 &= ~SPI_CR1_SPE;
    SPI2->CR1 &= ~SPI_CR1_DFF;
    SPI2->CR1 |= SPI_CR1_SPE;
    lcd_dma_busy = false;
}

/* ---------------- SPI-флеш ---------------- */
void hw_fl_cs(bool active)
{
    while (SPI1->SR & SPI_SR_BSY) {}
    GPIOA->BSRR = active ? (1u << (4 + 16)) : (1u << 4);
}

uint8_t hw_fl_xfer(uint8_t b)
{
    while (!(SPI1->SR & SPI_SR_TXE)) {}
    *(volatile uint8_t *)&SPI1->DR = b;
    while (!(SPI1->SR & SPI_SR_RXNE)) {}
    return *(volatile uint8_t *)&SPI1->DR;
}

/* ---------------- тач ---------------- */
bool hw_touch_read(uint16_t *x, uint16_t *y)
{
    uint8_t b[5];
    if (HAL_I2C_Mem_Read(&hi2c1, FT6336_ADDR, 0x02, I2C_MEMADD_SIZE_8BIT, b, 5, 5) != HAL_OK)
        return false;
    uint8_t n = b[0] & 0x0F;
    if (n == 0 || n > 2) return false;
    *x = ((uint16_t)(b[1] & 0x0F) << 8) | b[2];
    *y = ((uint16_t)(b[3] & 0x0F) << 8) | b[4];
    return true;
}

uint32_t hw_irq_save(void)      { uint32_t p = __get_PRIMASK(); __disable_irq(); return p; }
void     hw_irq_restore(uint32_t s) { if (!s) __enable_irq(); }
uint32_t hw_ms(void)            { return HAL_GetTick(); }
void     hw_delay_ms(uint32_t ms) { HAL_Delay(ms); }
void     hw_reset(void)         { NVIC_SystemReset(); }
