#pragma once

#ifndef DESKTOP_TEST
#include <hardware/gpio.h>
#endif

#include "std.h"

//
// Constants
//

#define LED_PIN      25
#define INPUT_LED    17
#define OUTPUT_LED   16
#define SIM_LED_PIN  18
#define PWM_INPUT_PIN 14
#define PWM_MIRROR_PIN 15

//
// Types
//

typedef enum {
    LED_RED = 0,
    LED_GREEN = 1,
} led_color;

#ifndef DESKTOP_TEST

//
// Test Device - simple struct with pointers to PWM outputs
//

typedef struct {
    u32 pwm_pin;
    u32 dac_c_pin;
    u32 dac_s_pin;
    led_color current_led;
} test_device;

static void device_init(test_device *dev, u32 pwm_pin, u32 dac_c_pin, u32 dac_s_pin) {
    dev->pwm_pin = pwm_pin;
    dev->dac_c_pin = dac_c_pin;
    dev->dac_s_pin = dac_s_pin;
    dev->current_led = LED_RED;
}

static void device_set_led(test_device *dev, u32 value) {
#ifndef DESKTOP_TEST
    gpio_put(OUTPUT_LED, value);
#endif
}

static u32 device_get_led(test_device *dev) {
#ifndef DESKTOP_TEST
    return gpio_get(INPUT_LED);
#else
    return 0;
#endif
}

static led_color device_get_led_color(test_device *dev) {
    u32 val = device_get_led(dev);
    return (val == 0) ? LED_RED : LED_GREEN;
}

#endif // DESKTOP_TEST