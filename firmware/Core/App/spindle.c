#include <math.h>
#include "spindle.h"
#include "motion.h"
#include "config.h"
#include "hw.h"

#define RING 64
static int32_t ring[RING];
static uint32_t ridx;
static volatile float rpm_f;
static volatile bool  running;
static volatile bool  knob_mode = true;
static volatile float rpm_cat = 300;
static float pot_f = 0, integ = 0;
static uint8_t div10;

void sp_init(void)
{
    int32_t e = sp_enc();
    for (int i = 0; i < RING; i++) ring[i] = e;
    running = false;
    hw_run(false);
    hw_pwm_spindle(0);
}

int32_t  sp_enc(void) { return hw_enc_count() * (CFG.enc_inv ? -1 : 1); }
uint16_t sp_cpr(void) { return (uint16_t)(CFG.enc_ppr * 4u); }

float rpm_from_vc(float vc, float dia)
{
    if (dia < 0.5f) dia = 0.5f;
    return 1000.0f * vc / (3.14159265f * dia);
}

static float clamp_rpm(float r)
{
    if (r < CFG.rpm_min) r = CFG.rpm_min;
    if (r > CFG.rpm_max) r = CFG.rpm_max;
    return r;
}

float sp_knob_rpm(void)
{
    float k = (pot_f - 40.0f) / (4095.0f - 80.0f);
    if (k < 0) k = 0;
    if (k > 1) k = 1;
    float r = CFG.rpm_min + (CFG.rpm_max - CFG.rpm_min) * k;
    return floorf(r / 10.0f + 0.5f) * 10.0f;
}

float sp_target(void) { return clamp_rpm(knob_mode ? sp_knob_rpm() : rpm_cat); }

void sp_tick_1k(void)
{
    int32_t e = sp_enc();
    ridx++;
    ring[ridx % RING] = e;
    float cpr = (float)sp_cpr();
    float r = (float)(e - ring[(ridx - 50) % RING]) * 60000.0f / (cpr * 50.0f);
    rpm_f += (r - rpm_f) * 0.2f;
    float cpt = (float)(e - ring[(ridx - 16) % RING]) / (16.0f * TICKS_PER_MS);
    mot_sync_ff(cpt);

    if (++div10 < 10) return;
    div10 = 0;
    float out = 0;
    if (running) {
        float t = sp_target();
        float span = (float)(CFG.rpm_max - CFG.rpm_min);
        float ff = CFG.pwm_min + (CFG.pwm_max - CFG.pwm_min) * (span > 1 ? (t - CFG.rpm_min) / span : 0);
        out = ff;
        if (CFG.rpm_pi) {
            float err = t - fabsf(rpm_f);
            integ += CFG.ki * err * 0.01f;
            if (integ > 300) integ = 300;
            if (integ < -300) integ = -300;
            out += CFG.kp * err + integ;
        }
        if (out < 0) out = 0;
        if (out > 1000) out = 1000;
    } else {
        integ = 0;
    }
    hw_pwm_spindle((uint16_t)out);
    hw_run(running);
}

void  sp_pot(uint16_t adc) { pot_f += ((float)adc - pot_f) * 0.15f; }
float sp_rpm(void)         { return rpm_f; }
void  sp_set_rpm(float rpm){ rpm_cat = clamp_rpm(rpm); knob_mode = false; }
void  sp_knob(bool on)     { knob_mode = on; }
bool  sp_is_knob(void)     { return knob_mode; }
bool  sp_running(void)     { return running; }
void  sp_start(void)       { running = true; }
void  sp_stop(void)        { running = false; }
