#pragma once

#ifndef DESKTOP_TEST
#include <hardware/pio.h>
#include <hardware/timer.h>
#include <pico/stdlib.h>
#include <PwmIn.pio.h>
#endif

#include "std.h"

//
// PWM Input - read PWM signals using PIO
//

#ifndef DESKTOP_TEST

typedef struct {
    PIO pio;
    u32 sm;
    u32 offset;
    pio_sm_config config;
    u32 pulsewidth;
    u32 period;
} pwm_in;

static pwm_in pwm_in_init(u32 pin) {
    PIO pio = pio0;
    u32 sm = 0;
    
    pio_gpio_init(pio, pin);
    u32 offset = pio_add_program(pio, &PwmIn_program);
    pio_sm_config c = PwmIn_program_get_default_config(offset);
    sm_config_set_jmp_pin(&c, pin);
    sm_config_set_in_pins(&c, pin);
    sm_config_set_in_shift(&c, false, false, 0);
    pio_sm_init(pio, sm, offset, &c);
    pio_sm_set_enabled(pio, sm, true);
    
    return (pwm_in) {
        .pio = pio,
        .sm = sm,
        .offset = offset,
        .config = c,
        .pulsewidth = 0,
        .period = 0
    };
}

static void pwm_in_resync(pwm_in *pwm) {
    // Restart the PIO program from its beginning, clear the FIFOs, and let it
    // wait for the next low-high edge. This guarantees that the next pair
    // pushed by the PIO belongs to one complete, fresh PWM period instead of
    // an old pair that was stuck in the FIFO.
    pio_sm_init(pwm->pio, pwm->sm, pwm->offset, &pwm->config);
    pio_sm_set_enabled(pwm->pio, pwm->sm, true);
}

static b32 pwm_in_read(pwm_in *pwm) {
    pwm_in_resync(pwm);

    u32 timeout = time_us_32() + 100000; // 100ms timeout
    while (pio_sm_get_rx_fifo_level(pwm->pio, pwm->sm) < 2) {
        if (time_us_32() > timeout) {
            return false;
        }
    }

    u32 pulsewidth = pio_sm_get(pwm->pio, pwm->sm);
    u32 period = pio_sm_get(pwm->pio, pwm->sm) + pulsewidth;

    // Measurements taken with 2 clock cycles per timer tick
    pwm->pulsewidth = 2 * pulsewidth;
    pwm->period = 2 * period;

    return true;
}

static f32 pwm_in_get_period(pwm_in *pwm) {
    if (!pwm_in_read(pwm)) return 0.0f;
    // One clock cycle = 1/125000000 seconds
    return (f32)pwm->period * 0.000000008f;
}

static f32 pwm_in_get_pulsewidth(pwm_in *pwm) {
    if (!pwm_in_read(pwm)) return 0.0f;
    return (f32)pwm->pulsewidth * 0.000000008f;
}

static f32 pwm_in_get_duty_cycle(pwm_in *pwm) {
    if (!pwm_in_read(pwm)) return 0.0f;
    if (pwm->period == 0) return 0.0f;
    return (f32)pwm->pulsewidth / (f32)pwm->period;
}

// Read all three values at once: [0]=pulsewidth, [1]=period, [2]=duty_cycle
static void pwm_in_read_all(pwm_in *pwm, f32 *out) {
    if (!pwm_in_read(pwm)) {
        out[0] = out[1] = out[2] = 0.0f;
        return;
    }
    out[0] = (f32)pwm->pulsewidth * 0.000000008f;
    out[1] = (f32)pwm->period * 0.000000008f;
    out[2] = (pwm->period > 0) ? ((f32)pwm->pulsewidth / (f32)pwm->period) : 0.0f;
}

#else
// Mock for desktop testing
typedef struct {
    u32 pulsewidth;
    u32 period;
} pwm_in;

static pwm_in pwm_in_init(u32 pin) { (void)pin; return (pwm_in){0,0}; }
static b32 pwm_in_read(pwm_in *pwm) { (void)pwm; return true; }
static f32 pwm_in_get_period(pwm_in *pwm) { (void)pwm; return 0.001f; }
static f32 pwm_in_get_pulsewidth(pwm_in *pwm) { (void)pwm; return 0.0004f; }
static f32 pwm_in_get_duty_cycle(pwm_in *pwm) { (void)pwm; return 0.41f; }
static void pwm_in_read_all(pwm_in *pwm, f32 *out) {
    out[0] = 0.0004f; out[1] = 0.001f; out[2] = 0.41f;
    (void)pwm;
}
#endif