#pragma once

#ifndef DESKTOP_TEST
#include <hardware/clocks.h>
#include <hardware/gpio.h>
#include <hardware/pwm.h>
#include <pico/stdlib.h>
#endif

#include "std.h"

//
// PWM Output - simple struct and functions
//

#ifndef DESKTOP_TEST

typedef struct {
    u32 pin;
    u32 slice_num;
    u32 frequency;
    f32 duty_cycle;
    u32 wrap;
    b32 enabled;
} pwm_out;

static pwm_out pwm_out_init(u32 pin) {
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_OUT);
    gpio_put(pin, 0);
    
    return (pwm_out) {
        .pin = pin,
        .slice_num = pwm_gpio_to_slice_num(pin),
        .frequency = 10000,
        .duty_cycle = 0.0f,
        .wrap = 65535,
        .enabled = false,
    };
}

static void pwm_out_configure(pwm_out *pwm, u32 freq, f32 duty) {
    if (freq < 1) freq = 1;
    if (freq > 125000000) freq = 125000000;
    pwm->frequency = freq;
    
    if (duty < 0.0f) duty = 0.0f;
    if (duty > 100.0f) duty = 100.0f;
    pwm->duty_cycle = duty;
    
    u32 sys_clk = clock_get_hz(clk_sys);
    f32 divider = (f32)sys_clk / ((f32)freq * 65536.0f);
    
    if (divider < 1.0f) {
        divider = 1.0f;
        pwm->wrap = (sys_clk / ((u32)divider * freq)) - 1;
    } else if (divider > 255.0f) {
        divider = 255.0f;
        pwm->wrap = (sys_clk / ((u32)divider * freq)) - 1;
    } else {
        pwm->wrap = 65535;
    }
    
    if (pwm->enabled) {
        pwm_set_clkdiv(pwm->slice_num, divider);
        pwm_set_wrap(pwm->slice_num, (u16)pwm->wrap);

        u32 level = (u32)((duty / 100.0f) * ((f32)pwm->wrap + 1.0f));
        pwm_set_gpio_level(pwm->pin, level);
    }
}

static void pwm_out_enable(pwm_out *pwm) {
    if (pwm->enabled) return;
    
    gpio_set_function(pwm->pin, GPIO_FUNC_PWM);
    pwm->slice_num = pwm_gpio_to_slice_num(pwm->pin);
    
    u32 sys_clk = clock_get_hz(clk_sys);
    f32 divider = (f32)sys_clk / ((f32)pwm->frequency * ((f32)pwm->wrap + 1.0f));
    
    pwm_config config = pwm_get_default_config();
    pwm_config_set_clkdiv(&config, divider);
    pwm_config_set_wrap(&config, pwm->wrap);
    pwm_init(pwm->slice_num, &config, true);
    
    u32 level = (u32)((pwm->duty_cycle / 100.0f) * ((f32)pwm->wrap + 1.0f));
    pwm_set_gpio_level(pwm->pin, level);
    
    pwm->enabled = true;
}

static void pwm_out_disable(pwm_out *pwm) {
    if (!pwm->enabled) return;
    
    pwm_set_enabled(pwm->slice_num, false);
    gpio_init(pwm->pin);
    gpio_set_dir(pwm->pin, GPIO_OUT);
    gpio_put(pwm->pin, 0);
    
    pwm->enabled = false;
}

static void pwm_out_set_duty(pwm_out *pwm, f32 duty) {
    if (duty < 0.0f) duty = 0.0f;
    if (duty > 100.0f) duty = 100.0f;
    pwm->duty_cycle = duty;
    
    if (pwm->enabled) {
        u32 level = (u32)((duty / 100.0f) * ((f32)pwm->wrap + 1.0f));
        pwm_set_gpio_level(pwm->pin, level);
    }
}

#else
// Mock for desktop testing
typedef struct {
    u32 pin;
    u32 slice_num;
    u32 frequency;
    f32 duty_cycle;
    u32 wrap;
    b32 enabled;
} pwm_out;

static pwm_out pwm_out_init(u32 pin) {
    return (pwm_out) { .pin = pin, .enabled = false };
}
static void pwm_out_configure(pwm_out *pwm, u32 freq, f32 duty) { (void)pwm; (void)freq; (void)duty; }
static void pwm_out_enable(pwm_out *pwm) { pwm->enabled = true; }
static void pwm_out_disable(pwm_out *pwm) { pwm->enabled = false; }
static void pwm_out_set_duty(pwm_out *pwm, f32 duty) { pwm->duty_cycle = duty; }
#endif