#pragma once

#include "std.h"
#include "test_device.h"

//
// Lookup Tables - measured BLD analog output vs PWM duty for different media
//
// Generated from BLD_PWM-analog_function.csv by:
//   python3 tools/bld_lookup.py --label 1578059 --write
//
// The tables are the exact 1578059 sensor measurement for WATER, TESZT FOLIA
// (blood) and AIR, RED/GREEN channels. The empty WATER group at the start of
// the block is ignored; the second WATER group is used.
//
// The measured sensor output is 0..5 V. The test device DAC output is
// 0..3.3 V, with an empirically calibrated maximum of 3.2208 V:
//
//     DAC voltage [V] = sensor voltage [V] / 5.0 V * 3.2208 V
//     DAC duty [%]    = DAC voltage [V] / 3.3 V * 100 %
//                     = sensor voltage [V] / 5.0 V * 97.6 %
//
// The PWM output full scale is 3.3 V, so the calibrated maximum is reached at
// 97.6 % duty. sim_get_dac_voltage() clamps the sensor input to 5.0 V.
//

#define SIM_NUM_ENTRIES 22
#define SIM_SENSOR_MAX_VOLTAGE 5.0f
#define SIM_DAC_MAX_VOLTAGE 3.3f
#define SIM_DAC_CALIBRATION 0.976f
#define SIM_DAC_MAX_CALIBRATED_V (SIM_DAC_MAX_VOLTAGE * SIM_DAC_CALIBRATION)
#define SIM_SENSOR_TO_DAC_SCALE (SIM_DAC_MAX_CALIBRATED_V / SIM_SENSOR_MAX_VOLTAGE)

// Exponential smoothing of the measured PWM duty. The BLD PWM jitters slightly
// (control-loop dither), which would otherwise make the DAC output flicker
// between adjacent lookup values. 1.0 disables smoothing; smaller values are
// stronger (alpha 0.15 at ~100 Hz gives a time constant of ~67 ms).
#define SIM_PWM_FILTER_ALPHA 0.15f

// BEGIN GENERATED LOOKUP TABLES
static const u8 sim_pwm_values[SIM_NUM_ENTRIES] = {
    1, 5, 10, 15, 20, 25, 30, 35, 40, 45,
    50, 55, 60, 65, 70, 75, 80, 85, 90, 91,
    95, 99
};

static const f32 sim_sensor_water_red[SIM_NUM_ENTRIES] = {
    5.04f, 5.04f, 5.04f, 5.04f, 5.04f, 5.04f, 5.04f, 4.79f, 4.43f, 4.06f,
    3.69f, 3.32f, 2.95f, 2.58f, 2.22f, 1.85f, 1.48f, 1.11f, 0.74f, 0.67f,
    0.37f, 0.08f,
};

static const f32 sim_sensor_water_green[SIM_NUM_ENTRIES] = {
    5.04f, 5.04f, 5.04f, 4.89f, 4.60f, 4.32f, 4.03f, 3.75f, 3.46f, 3.17f,
    2.88f, 2.59f, 2.31f, 2.02f, 1.73f, 1.44f, 1.16f, 0.87f, 0.58f, 0.52f,
    0.29f, 0.07f,
};

static const f32 sim_sensor_blood_red[SIM_NUM_ENTRIES] = {
    5.04f, 5.04f, 5.04f, 5.04f, 5.04f, 4.74f, 4.43f, 4.11f, 3.81f, 3.48f,
    3.16f, 2.85f, 2.53f, 2.21f, 1.90f, 1.58f, 1.26f, 0.95f, 0.63f, 0.57f,
    0.30f, 0.06f,
};

static const f32 sim_sensor_blood_green[SIM_NUM_ENTRIES] = {
    2.55f, 2.45f, 2.32f, 2.19f, 2.06f, 1.93f, 1.80f, 1.68f, 1.55f, 1.42f,
    1.29f, 1.16f, 1.03f, 0.90f, 0.77f, 0.64f, 0.51f, 0.38f, 0.27f, 0.24f,
    0.13f, 0.02f,
};

static const f32 sim_sensor_air_red[SIM_NUM_ENTRIES] = {
    2.91f, 2.80f, 2.65f, 2.50f, 2.36f, 2.21f, 2.06f, 1.91f, 1.77f, 1.62f,
    1.47f, 1.32f, 1.18f, 1.03f, 0.88f, 0.73f, 0.58f, 0.44f, 0.29f, 0.28f,
    0.15f, 0.03f,
};

static const f32 sim_sensor_air_green[SIM_NUM_ENTRIES] = {
    2.31f, 2.22f, 2.10f, 1.98f, 1.87f, 1.75f, 1.63f, 1.52f, 1.40f, 1.28f,
    1.17f, 1.05f, 0.93f, 0.81f, 0.70f, 0.58f, 0.46f, 0.34f, 0.24f, 0.21f,
    0.11f, 0.02f,
};
// END GENERATED LOOKUP TABLES

typedef enum {
    MEDIUM_WATER = 0,
    MEDIUM_BLOOD = 1,
    MEDIUM_AIR = 2,
} medium_type;

//
// Simulation State
//

typedef struct {
    medium_type medium;
    led_color input_led;
    f32 pwm_percent;
} sim_state;

static sim_state sim = {
    .medium = MEDIUM_WATER,
    .input_led = LED_RED,
    .pwm_percent = 0.0f
};

static f32 sim_pwm_filter_state = 0.0f;
static b32 sim_pwm_filter_valid = false;

static void sim_reset_pwm_filter(void) {
    sim_pwm_filter_state = 0.0f;
    sim_pwm_filter_valid = false;
}

static f32 sim_filter_pwm_duty(f32 duty) {
    if (!sim_pwm_filter_valid) {
        sim_pwm_filter_state = duty;
        sim_pwm_filter_valid = true;
    } else {
        sim_pwm_filter_state += SIM_PWM_FILTER_ALPHA * (duty - sim_pwm_filter_state);
    }
    return sim_pwm_filter_state;
}

static void sim_set_medium(medium_type m) {
    sim.medium = m;
}

static const char *sim_medium_name(medium_type m) {
    if (m == MEDIUM_WATER) return "WATER";
    if (m == MEDIUM_BLOOD) return "BLOOD (TESZT FOLIA)";
    if (m == MEDIUM_AIR) return "AIR";
    return "UNKNOWN";
}

static const char *sim_medium_short_name(medium_type m) {
    if (m == MEDIUM_WATER) return "WATER";
    if (m == MEDIUM_BLOOD) return "BLOOD";
    if (m == MEDIUM_AIR) return "AIR";
    return "UNKNOWN";
}

static void sim_set_led_color(led_color c) {
    sim.input_led = c;
}

static void sim_set_pwm(f32 percent) {
    if (percent < 0.0f) percent = 0.0f;
    if (percent > 100.0f) percent = 100.0f;
    sim.pwm_percent = percent;
}

static const f32 *sim_get_sensor_table(led_color color) {
    if (sim.medium == MEDIUM_WATER) {
        return (color == LED_RED) ? sim_sensor_water_red : sim_sensor_water_green;
    } else if (sim.medium == MEDIUM_BLOOD) {
        return (color == LED_RED) ? sim_sensor_blood_red : sim_sensor_blood_green;
    } else {
        return (color == LED_RED) ? sim_sensor_air_red : sim_sensor_air_green;
    }
}

static f32 sim_get_sensor_voltage(led_color color) {
    const f32 *table = sim_get_sensor_table(color);
    f32 pwm = sim.pwm_percent;

    if (pwm <= sim_pwm_values[0]) {
        return table[0];
    }

    for (i32 i = 0; i < SIM_NUM_ENTRIES - 1; i++) {
        if (pwm >= sim_pwm_values[i] && pwm <= sim_pwm_values[i + 1]) {
            f32 x0 = (f32)sim_pwm_values[i];
            f32 x1 = (f32)sim_pwm_values[i + 1];
            f32 y0 = table[i];
            f32 y1 = table[i + 1];
            f32 t = (f32)(pwm - x0) / (x1 - x0);
            return y0 + t * (y1 - y0);
        }
    }

    return table[SIM_NUM_ENTRIES - 1];
}

static f32 sim_get_dac_voltage(led_color color) {
    f32 sensor_voltage = sim_get_sensor_voltage(color);

    if (sensor_voltage < 0.0f) sensor_voltage = 0.0f;
    if (sensor_voltage > SIM_SENSOR_MAX_VOLTAGE) {
        sensor_voltage = SIM_SENSOR_MAX_VOLTAGE;
    }

    return sensor_voltage * SIM_SENSOR_TO_DAC_SCALE;
}

static f32 sim_voltage_to_duty_cycle(f32 voltage) {
    if (voltage < 0.0f) return 0.0f;
    if (voltage > SIM_DAC_MAX_VOLTAGE) return 100.0f;

    return (voltage / SIM_DAC_MAX_VOLTAGE) * 100.0f;
}
