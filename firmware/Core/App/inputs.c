#include "inputs.h"

#define DEB_MS 8
static uint8_t cnt[8];
static volatile uint32_t st, evt_ui;

uint32_t in_tick_1k(void)
{
    uint32_t prev = st;
    uint32_t raw = hw_inputs_raw();
    for (int i = 0; i < 6; i++) {
        uint32_t b = 1u << i;
        bool r = (raw & b) != 0, s = (st & b) != 0;
        if (r == s) { cnt[i] = 0; continue; }
        if (++cnt[i] >= DEB_MS) {
            cnt[i] = 0;
            if (r) st |= b; else st &= ~b;
        }
    }
    return st & ~prev;   /* новые нажатия */
}

uint32_t in_state(void) { return st; }

uint32_t in_take_ui(uint32_t mask)
{
    uint32_t irq = hw_irq_save();
    uint32_t e = evt_ui & mask;
    evt_ui &= ~mask;
    hw_irq_restore(irq);
    return e;
}

void in_post_ui(uint32_t bits)
{
    uint32_t irq = hw_irq_save();
    evt_ui |= bits;
    hw_irq_restore(irq);
}
