#include "w25q.h"
#include "hw.h"

static void cmd_addr(uint8_t cmd, uint32_t a)
{
    hw_fl_xfer(cmd);
    hw_fl_xfer((uint8_t)(a >> 16));
    hw_fl_xfer((uint8_t)(a >> 8));
    hw_fl_xfer((uint8_t)a);
}

static void wait_busy(void)
{
    hw_fl_cs(true);
    hw_fl_xfer(0x05);
    while (hw_fl_xfer(0xFF) & 1) {}
    hw_fl_cs(false);
}

static void wren(void)
{
    hw_fl_cs(true);
    hw_fl_xfer(0x06);
    hw_fl_cs(false);
}

uint32_t w25_id(void)
{
    hw_fl_cs(true);
    hw_fl_xfer(0x9F);
    uint32_t id = (uint32_t)hw_fl_xfer(0xFF) << 16;
    id |= (uint32_t)hw_fl_xfer(0xFF) << 8;
    id |= hw_fl_xfer(0xFF);
    hw_fl_cs(false);
    return id;
}

void w25_read(uint32_t addr, void *buf, uint32_t len)
{
    uint8_t *p = buf;
    hw_fl_cs(true);
    cmd_addr(0x03, addr);
    while (len--) *p++ = hw_fl_xfer(0xFF);
    hw_fl_cs(false);
}

void w25_write(uint32_t addr, const void *buf, uint32_t len)
{
    const uint8_t *p = buf;
    while (len) {
        uint32_t n = 256u - (addr & 0xFFu);
        if (n > len) n = len;
        wren();
        hw_fl_cs(true);
        cmd_addr(0x02, addr);
        for (uint32_t i = 0; i < n; i++) hw_fl_xfer(p[i]);
        hw_fl_cs(false);
        wait_busy();
        addr += n; p += n; len -= n;
    }
}

void w25_erase4k(uint32_t addr)
{
    wren();
    hw_fl_cs(true);
    cmd_addr(0x20, addr);
    hw_fl_cs(false);
    wait_busy();
}

void w25_erase64k(uint32_t addr)
{
    wren();
    hw_fl_cs(true);
    cmd_addr(0xD8, addr);
    hw_fl_cs(false);
    wait_busy();
}
