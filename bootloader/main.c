/* Загрузчик ELS (STM32F411CEU6, 16 КБ, сектор 0).
 * Работает на HSI 16 МГц, без HAL. Если в W25Q64 лежит новый образ (заголовок PENDING и CRC
 * совпадает) — стирает секторы 1..7, пишет образ с 0x08004000, проверяет CRC и помечает DONE.
 * Затем передаёт управление приложению. Пропадание питания во время записи безопасно:
 * заголовок остаётся PENDING, при следующем включении запись повторится.
 * Светодиод PC13: мигает во время записи; быстро мигает — нет приложения. */
#include "stm32f4xx.h"
#include <stdint.h>

#define APP_ADDR         0x08004000UL
#define APP_MAX_SIZE     (512UL * 1024UL - 16UL * 1024UL)
#define FLASH_FW_HDR     0x100000UL
#define FLASH_FW_IMG     0x110000UL
#define FW_MAGIC         0x464C5345UL
#define FW_STATE_PENDING 0x5A5A5A5AUL

typedef struct { uint32_t magic, size, crc, state; } fw_hdr_t;

static void delay(volatile uint32_t n) { while (n--) {} }
static void led(int on) { GPIOC->BSRR = on ? (1u << 29) : (1u << 13); }

/* ---------- SPI1: PA4 CS, PA5 SCK, PA6 MISO, PA7 MOSI ---------- */
static void spi_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_GPIOCEN;
    RCC->APB2ENR |= RCC_APB2ENR_SPI1EN;
    (void)RCC->APB2ENR;
    GPIOA->BSRR = 1u << 4;
    GPIOA->MODER = (GPIOA->MODER & ~(0xFFu << 8)) | (1u << 8) | (2u << 10) | (2u << 12) | (2u << 14);
    GPIOA->OSPEEDR |= 0xFFu << 8;
    GPIOA->AFR[0] = (GPIOA->AFR[0] & ~(0xFFFFu << 20)) | (5u << 20) | (5u << 24) | (5u << 28);
    GPIOC->MODER = (GPIOC->MODER & ~(3u << 26)) | (1u << 26);
    led(0);
    SPI1->CR1 = SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI;   /* 16 МГц / 2 */
    SPI1->CR1 |= SPI_CR1_SPE;
}

static void spi_deinit(void)
{
    SPI1->CR1 = 0;
    RCC->APB2RSTR |= RCC_APB2RSTR_SPI1RST;
    RCC->APB2RSTR &= ~RCC_APB2RSTR_SPI1RST;
    RCC->APB2ENR &= ~RCC_APB2ENR_SPI1EN;
}

static uint8_t xfer(uint8_t b)
{
    while (!(SPI1->SR & SPI_SR_TXE)) {}
    *(volatile uint8_t *)&SPI1->DR = b;
    while (!(SPI1->SR & SPI_SR_RXNE)) {}
    return *(volatile uint8_t *)&SPI1->DR;
}
static void cs(int a) { while (SPI1->SR & SPI_SR_BSY) {} GPIOA->BSRR = a ? (1u << 20) : (1u << 4); }

static void fl_read(uint32_t a, void *buf, uint32_t n)
{
    uint8_t *p = buf;
    cs(1);
    xfer(0x03); xfer((uint8_t)(a >> 16)); xfer((uint8_t)(a >> 8)); xfer((uint8_t)a);
    while (n--) *p++ = xfer(0xFF);
    cs(0);
}

static void fl_write_word(uint32_t a, uint32_t v)
{
    cs(1); xfer(0x06); cs(0);
    cs(1);
    xfer(0x02); xfer((uint8_t)(a >> 16)); xfer((uint8_t)(a >> 8)); xfer((uint8_t)a);
    for (int i = 0; i < 4; i++) xfer((uint8_t)(v >> (8 * i)));
    cs(0);
    cs(1); xfer(0x05); while (xfer(0xFF) & 1) {} cs(0);
}

/* ---------- CRC32 (как в приложении) ---------- */
static uint32_t crc32_update(uint32_t crc, const uint8_t *p, uint32_t len)
{
    static const uint32_t t[16] = {
        0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
        0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C, 0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C };
    crc = ~crc;
    while (len--) {
        crc = t[(crc ^ *p) & 0x0F] ^ (crc >> 4);
        crc = t[(crc ^ (*p >> 4)) & 0x0F] ^ (crc >> 4);
        p++;
    }
    return ~crc;
}

/* ---------- внутренняя флеш ---------- */
static void flash_wait(void) { while (FLASH->SR & FLASH_SR_BSY) {} }

static void flash_unlock(void)
{
    if (FLASH->CR & FLASH_CR_LOCK) { FLASH->KEYR = 0x45670123u; FLASH->KEYR = 0xCDEF89ABu; }
    FLASH->SR = 0xF3u;   /* сброс EOP, OPERR, WRPERR, PGAERR, PGPERR, PGSERR */
}

static void flash_erase_sector(uint32_t s)
{
    flash_wait();
    FLASH->CR = FLASH_CR_PSIZE_1 | FLASH_CR_SER | (s << 3);
    FLASH->CR |= FLASH_CR_STRT;
    flash_wait();
    FLASH->CR = 0;
}

static int flash_word(uint32_t addr, uint32_t v)
{
    flash_wait();
    FLASH->CR = FLASH_CR_PSIZE_1 | FLASH_CR_PG;
    *(volatile uint32_t *)addr = v;
    flash_wait();
    FLASH->CR = 0;
    return *(volatile uint32_t *)addr == v;
}

static uint32_t sector_start(int s)
{
    static const uint32_t a[8] = { 0x08000000, 0x08004000, 0x08008000, 0x0800C000,
                                   0x08010000, 0x08020000, 0x08040000, 0x08060000 };
    return a[s];
}

static int app_valid(void)
{
    uint32_t sp = *(volatile uint32_t *)APP_ADDR, rv = *(volatile uint32_t *)(APP_ADDR + 4);
    return (sp & 0xFFF00000u) == 0x20000000u && rv >= APP_ADDR && rv < APP_ADDR + APP_MAX_SIZE;
}

static void update(void)
{
    fw_hdr_t h;
    static uint8_t buf[1024];
    fl_read(FLASH_FW_HDR, &h, sizeof h);
    if (h.magic != FW_MAGIC || h.state != FW_STATE_PENDING || h.size < 1024 || h.size > APP_MAX_SIZE) return;

    uint32_t crc = 0;
    for (uint32_t a = 0; a < h.size; a += sizeof buf) {
        uint32_t n = h.size - a > sizeof buf ? sizeof buf : h.size - a;
        fl_read(FLASH_FW_IMG + a, buf, n);
        crc = crc32_update(crc, buf, n);
    }
    if (crc != h.crc) return;                         /* буфер испорчен — не трогаем приложение */

    flash_unlock();
    for (int s = 1; s < 8; s++) {
        if (sector_start(s) >= APP_ADDR + h.size) break;
        led(s & 1);
        flash_erase_sector((uint32_t)s);
    }
    for (uint32_t a = 0; a < h.size; a += sizeof buf) {
        uint32_t n = h.size - a > sizeof buf ? sizeof buf : h.size - a;
        fl_read(FLASH_FW_IMG + a, buf, n);
        for (uint32_t i = n; i & 3; i++) buf[i] = 0xFF;
        for (uint32_t i = 0; i < n; i += 4) {
            uint32_t w = buf[i] | (buf[i + 1] << 8) | (buf[i + 2] << 16) | ((uint32_t)buf[i + 3] << 24);
            flash_word(APP_ADDR + a + i, w);
        }
        led((a >> 13) & 1);
    }
    FLASH->CR |= FLASH_CR_LOCK;

    if (crc32_update(0, (const uint8_t *)APP_ADDR, h.size) == h.crc)
        fl_write_word(FLASH_FW_HDR + 12, 0x00000000u);   /* DONE */
}

int main(void)
{
    spi_init();
    delay(20000);
    update();
    spi_deinit();
    led(0);

    if (app_valid()) {
        uint32_t sp = *(volatile uint32_t *)APP_ADDR;
        uint32_t rv = *(volatile uint32_t *)(APP_ADDR + 4);
        __disable_irq();
        SysTick->CTRL = 0;
        for (int i = 0; i < 8; i++) { NVIC->ICER[i] = 0xFFFFFFFFu; NVIC->ICPR[i] = 0xFFFFFFFFu; }
        SCB->VTOR = APP_ADDR;
        __set_MSP(sp);
        __enable_irq();
        ((void (*)(void))rv)();
    }
    for (;;) { led(1); delay(200000); led(0); delay(200000); }
}
