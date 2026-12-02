#include <stdio.h>
#include <pico/stdlib.h>

#include "std.h"
#include "test_device.h"
#include "pwm_out.h"
#include "pwm_in.h"
#include "simulator.h"
#include "menu.h"

#ifndef DESKTOP_TEST
#include <hardware/gpio.h>
#include <pico/time.h>
#endif

typedef enum {
    SIM_LED_AUTO,
    SIM_LED_RED,
    SIM_LED_GREEN,
} sim_led_mode;

static sim_led_mode g_sim_led_mode = SIM_LED_AUTO;

static const char *sim_led_mode_name(sim_led_mode mode) {
    if (mode == SIM_LED_RED) return "RED (fixed)";
    if (mode == SIM_LED_GREEN) return "GREEN (fixed)";
    return "AUTO (1 Hz)";
}

static b32 sim_switch_led_mode_from_key(char key) {
    if (key == 'r' || key == 'R') {
        g_sim_led_mode = SIM_LED_RED;
        return true;
    }
    if (key == 'g' || key == 'G') {
        g_sim_led_mode = SIM_LED_GREEN;
        return true;
    }
    if (key == 't' || key == 'T') {
        g_sim_led_mode = SIM_LED_AUTO;
        return true;
    }
    return false;
}

typedef enum {
    GP16_MODE_PASS,
    GP16_MODE_RED,
    GP16_MODE_GREEN,
    GP16_MODE_SIM,
} gp16_mode;

typedef enum {
    SIM_SOURCE_SIM,
    SIM_SOURCE_INPUT,
    SIM_SOURCE_OUTPUT,
} sim_source;

typedef enum {
    GP15_MODE_ECHO,
    GP15_MODE_FIXED,
} gp15_mode;

static gp16_mode g_gp16_mode = GP16_MODE_PASS;
static sim_source g_sim_source = SIM_SOURCE_INPUT;
static gp15_mode g_gp15_mode = GP15_MODE_ECHO;
static u32 g_gp15_fixed_frequency = 10000;
static f32 g_gp15_fixed_duty = 41.0f;

static const char *gp16_mode_name(gp16_mode mode) {
    if (mode == GP16_MODE_RED) return "RED (fixed)";
    if (mode == GP16_MODE_GREEN) return "GREEN (fixed)";
    if (mode == GP16_MODE_SIM) return "SIM (GP18)";
    return "PASS (GP17)";
}

static const char *sim_source_name(sim_source source) {
    if (source == SIM_SOURCE_INPUT) return "INPUT (GP17)";
    if (source == SIM_SOURCE_OUTPUT) return "OUTPUT (GP16)";
    return "SIM (GP18)";
}

static const char *gp15_mode_name(gp15_mode mode) {
    return (mode == GP15_MODE_FIXED) ? "CUSTOM" : "ECHO (GP14)";
}

//
// Global state
//

#ifndef DESKTOP_TEST

static pwm_out g_pwm = {0};
static pwm_out g_dac_supervisor = {0};
static pwm_out g_dac_controller = {0};
static pwm_out g_pwm_mirror = {0};
static pwm_in g_pwm_reader = {0};
static b32 g_pwm_reader_init = false;
static b32 g_pwm_mirror_init = false;

static b32 g_dac_supervisor_init = false;
static b32 g_dac_controller_init = false;
static b32 g_pwm_init = false;

typedef enum {
    SIM_TEST_SAME,
    SIM_TEST_SUP_OFFSET,
    SIM_TEST_CON_OFFSET,
    SIM_TEST_SUP_ONLY,
    SIM_TEST_CON_ONLY,
} sim_test_type;

static sim_test_type g_sim_test = SIM_TEST_SAME;
static f32 g_sim_offset = 0.5f;
static b32 g_sim_supervisor_enabled = true;
static b32 g_sim_controller_enabled = true;
static volatile b32 g_sim_running = false;
static led_color g_gp16_sim_led = LED_RED;

static b32 g_sim_sup_override_enabled = false;
static b32 g_sim_con_override_enabled = false;
static f32 g_sim_sup_red_v = 0.0f;
static f32 g_sim_sup_green_v = 0.0f;
static f32 g_sim_con_red_v = 0.0f;
static f32 g_sim_con_green_v = 0.0f;

static f32 sim_read_voltage(const char *label) {
    printf("%s voltage (0.0 - 3.3 V): ", label);
    input_read(global_menu.input, sizeof(global_menu.input));
    f32 voltage = input_parse_float(global_menu.input);
    if (voltage < 0.0f) voltage = 0.0f;
    if (voltage > 3.3f) voltage = 3.3f;
    return voltage;
}

static void sim_voltage_override_menu(void) {
    int pending;
    while ((pending = getchar_timeout_us(0)) == '\r' || pending == '\n') { }

    while (true) {
        printf("\n=== SIM VOLTAGE OVERRIDE ===\n");
        printf("SUP: RED %.2fV GREEN %.2fV [%s]\n",
               g_sim_sup_red_v, g_sim_sup_green_v,
               g_sim_sup_override_enabled ? "ON" : "OFF");
        printf("CON: RED %.2fV GREEN %.2fV [%s]\n",
               g_sim_con_red_v, g_sim_con_green_v,
               g_sim_con_override_enabled ? "ON" : "OFF");
        printf("1: Set SUP RED voltage\n");
        printf("2: Set SUP GREEN voltage\n");
        printf("3: Set CON RED voltage\n");
        printf("4: Set CON GREEN voltage\n");
        printf("5: Toggle SUP override\n");
        printf("6: Toggle CON override\n");
        printf("7: Disable both overrides\n");
        printf("0: Back to simulation\n");
        printf("Select option: ");

        input_read(global_menu.input, sizeof(global_menu.input));
        i32 choice = input_parse_int(global_menu.input);

        switch (choice) {
            case 1: g_sim_sup_red_v = sim_read_voltage("SUP RED"); g_sim_sup_override_enabled = true; break;
            case 2: g_sim_sup_green_v = sim_read_voltage("SUP GREEN"); g_sim_sup_override_enabled = true; break;
            case 3: g_sim_con_red_v = sim_read_voltage("CON RED"); g_sim_con_override_enabled = true; break;
            case 4: g_sim_con_green_v = sim_read_voltage("CON GREEN"); g_sim_con_override_enabled = true; break;
            case 5: g_sim_sup_override_enabled = !g_sim_sup_override_enabled; break;
            case 6: g_sim_con_override_enabled = !g_sim_con_override_enabled; break;
            case 7:
                g_sim_sup_override_enabled = false;
                g_sim_con_override_enabled = false;
                break;
            case 0: return;
            default: printf("Invalid option.\n"); break;
        }
    }
}

static b32 sim_switch_medium_from_key(char key) {
    if (key == 'w' || key == 'W' || key == '1') {
        sim_set_medium(MEDIUM_WATER);
        return true;
    }
    if (key == 'b' || key == 'B' || key == '2') {
        sim_set_medium(MEDIUM_BLOOD);
        return true;
    }
    if (key == 'a' || key == 'A' || key == '3') {
        sim_set_medium(MEDIUM_AIR);
        return true;
    }
    return false;
}

static led_color read_input_led(void) {
    return (gpio_get(INPUT_LED) == 0) ? LED_RED : LED_GREEN;
}

static led_color read_output_led(void) {
    return (gpio_get(OUTPUT_LED) == 0) ? LED_RED : LED_GREEN;
}

static void update_output_led(void) {
    if (g_gp16_mode == GP16_MODE_RED) {
        gpio_put(OUTPUT_LED, 0);
    } else if (g_gp16_mode == GP16_MODE_GREEN) {
        gpio_put(OUTPUT_LED, 1);
    } else if (g_gp16_mode == GP16_MODE_SIM) {
        gpio_put(OUTPUT_LED, (g_gp16_sim_led == LED_GREEN) ? 1 : 0);
    } else {
        gpio_put(OUTPUT_LED, gpio_get(INPUT_LED));
    }
}

typedef struct {
    f32 sup_voltage;
    f32 con_voltage;
    f32 sup_duty;
    f32 con_duty;
} dac_levels;

static led_color dac_source_led(led_color sim_led) {
    if (g_sim_source == SIM_SOURCE_INPUT) return read_input_led();
    if (g_sim_source == SIM_SOURCE_OUTPUT) return read_output_led();
    return sim_led;
}

static dac_levels compute_dac_levels(led_color dac_led) {
    f32 voltage = sim_get_dac_voltage(dac_led);

    f32 sup_voltage = voltage;
    f32 con_voltage = voltage;

    if (g_sim_supervisor_enabled && g_sim_controller_enabled) {
        if (g_sim_test == SIM_TEST_SUP_OFFSET) {
            con_voltage = sup_voltage + g_sim_offset;
        } else if (g_sim_test == SIM_TEST_CON_OFFSET) {
            sup_voltage = con_voltage + g_sim_offset;
        }
    } else if (!g_sim_supervisor_enabled) {
        sup_voltage = 0.0f;
    } else if (!g_sim_controller_enabled) {
        con_voltage = 0.0f;
    }

    if (g_sim_supervisor_enabled && g_sim_sup_override_enabled) {
        sup_voltage = (dac_led == LED_RED) ? g_sim_sup_red_v : g_sim_sup_green_v;
    }
    if (g_sim_controller_enabled && g_sim_con_override_enabled) {
        con_voltage = (dac_led == LED_RED) ? g_sim_con_red_v : g_sim_con_green_v;
    }

    dac_levels levels;
    levels.sup_voltage = sup_voltage;
    levels.con_voltage = con_voltage;
    levels.sup_duty = sim_voltage_to_duty_cycle(sup_voltage);
    levels.con_duty = sim_voltage_to_duty_cycle(con_voltage);
    return levels;
}

static void apply_dac_levels(const dac_levels *levels) {
    if (g_sim_supervisor_enabled && g_dac_supervisor.enabled) {
        pwm_out_set_duty(&g_dac_supervisor, levels->sup_duty);
    }
    if (g_sim_controller_enabled && g_dac_controller.enabled) {
        pwm_out_set_duty(&g_dac_controller, levels->con_duty);
    }
}

static void pwm_mirror_start(void) {
    if (!g_pwm_mirror_init) {
        g_pwm_mirror = pwm_out_init(PWM_MIRROR_PIN);
        g_pwm_mirror_init = true;
    }
    pwm_out_configure(&g_pwm_mirror, 10000, 0.0f);
    pwm_out_enable(&g_pwm_mirror);
}

static void pwm_mirror_apply(u32 frequency, f32 duty) {
    if (!g_pwm_mirror_init) {
        return;
    }

    f32 current = (f32)g_pwm_mirror.frequency;
    f32 diff = (f32)frequency - current;
    if (diff < 0.0f) diff = -diff;

    // Reconfigure only on a meaningful frequency change to avoid glitches.
    if (current <= 0.0f || diff > current * 0.01f) {
        pwm_out_configure(&g_pwm_mirror, frequency, duty);
    } else {
        pwm_out_set_duty(&g_pwm_mirror, duty);
    }
}

static void pwm_mirror_update(f32 period, f32 duty_fraction) {
    if (!g_pwm_mirror_init || period <= 0.0f) {
        return;
    }

    pwm_mirror_apply((u32)(1.0f / period + 0.5f), duty_fraction * 100.0f);
}

static void pwm_mirror_stop(void) {
    if (g_pwm_mirror_init) {
        pwm_out_disable(&g_pwm_mirror);
    }
}

static void input_led_irq(uint gpio, u32 events) {
    (void)gpio;
    (void)events;

    update_output_led();

    if (!g_sim_running || g_sim_source == SIM_SOURCE_SIM) {
        return;
    }

    led_color dac_led = (g_sim_source == SIM_SOURCE_INPUT)
                            ? read_input_led()
                            : read_output_led();
    sim_set_led_color(dac_led);

    dac_levels levels = compute_dac_levels(dac_led);
    apply_dac_levels(&levels);
}

#else

static pwm_out g_pwm = {0};
static pwm_out g_dac_supervisor = {0};
static pwm_out g_dac_controller = {0};
static pwm_in g_pwm_reader = {0};

static b32 g_dac_supervisor_init = false;
static b32 g_dac_controller_init = false;
static b32 g_pwm_init = false;

#endif

static f32 g_dac_supervisor_setpoint = 0.0f;
static f32 g_dac_controller_setpoint = 0.0f;

//
// Page Render Functions
//

menu_state page_main_render(void) {
    printf("\n=== MAIN MENU ===\n");
    printf("1: Check LED states\n");
    printf("2: Set simulated LED (GP18)\n");
    printf("3: Simulation TEST (PWM -> DAC)\n");
    printf("4: Configure PWM\n");
    printf("5: Measure PWM\n");
    printf("6: Run DAC Supervisor Test\n");
    printf("7: Run DAC Controller Test\n");
    printf("8: Set DAC output voltages\n");
    printf("9: Simulation test config (medium, offsets)\n");
    printf("10: GP16 mode / DAC source\n");
    printf("Select option: ");
    return MENU_STATE_MAIN;
}

menu_state page_main_execute(void) {
    input_read(global_menu.input, sizeof(global_menu.input));
    i32 choice = input_parse_int(global_menu.input);
    
    switch (choice) {
        case 1: return MENU_STATE_CHECK_LED;
        case 2: return MENU_STATE_SET_LED;
        case 3: return MENU_STATE_SIMULATION;
        case 4: return MENU_STATE_PWM_CONFIG;
        case 5: return MENU_STATE_PWM_MEASURE;
        case 6: return MENU_STATE_DAC_SUPERVISOR;
        case 7: return MENU_STATE_DAC_CONTROLLER;
        case 8: return MENU_STATE_DAC_SET_VOLTAGE;
        case 9: return MENU_STATE_SIM_TEST;
        case 10: return MENU_STATE_GP16_MODE;
        default: return MENU_STATE_MAIN;
    }
}

menu_state page_check_led_render(void) {
    printf("\n=== CHECK LED STATES ===\n");
    printf("Input: GP17, Output: GP16\n");
    return MENU_STATE_CHECK_LED;
}

menu_state page_check_led_execute(void) {
#ifndef DESKTOP_TEST
    u32 in_val = gpio_get(INPUT_LED);
    u32 out_val = gpio_get(OUTPUT_LED);
#else
    u32 in_val = 0;
    u32 out_val = 0;
#endif
    printf("Input LED  (GP17): %s\n", in_val == 0 ? "RED" : "GREEN");
    printf("Output LED (GP16): %s\n", out_val == 0 ? "RED" : "GREEN");
#ifndef DESKTOP_TEST
    sleep_ms(300);
#endif
    return MENU_STATE_MAIN;
}

menu_state page_set_led_render(void) {
    printf("\n=== SET SIMULATED LED (GP18) ===\n");
    printf("Current: %s\n", sim_led_mode_name(g_sim_led_mode));
    printf("0: AUTO (1 Hz)\n");
    printf("1: RED (fixed)\n");
    printf("2: GREEN (fixed)\n");
    printf("Select: ");
    return MENU_STATE_SET_LED;
}

menu_state page_set_led_execute(void) {
    input_read(global_menu.input, sizeof(global_menu.input));
    i32 val = input_parse_int(global_menu.input);
    
    if (val >= 0 && val <= 2) {
        g_sim_led_mode = (sim_led_mode)val;
#ifndef DESKTOP_TEST
        gpio_put(SIM_LED_PIN, (g_sim_led_mode == SIM_LED_GREEN) ? 1 : 0);
#endif
        printf("Simulated LED set to %s\n", sim_led_mode_name(g_sim_led_mode));
    } else {
        printf("Invalid selection - must be 0, 1 or 2.\n");
    }
#ifndef DESKTOP_TEST
    sleep_ms(300);
#endif
    return MENU_STATE_MAIN;
}

menu_state page_simulation_render(void) {
    printf("\n=== SIMULATION TEST ===\n");
    printf("Generates RED/GREEN on GP18, forwards GP17 to GP16, outputs DAC\n");
    printf("Medium: %s | change in menu 9\n", sim_medium_name(sim.medium));
    printf("GP16: %s | DAC source: %s (menu 10)\n",
           gp16_mode_name(g_gp16_mode), sim_source_name(g_sim_source));
    printf("GP15: %s (fixed: %u Hz / %.1f %%)\n",
           gp15_mode_name(g_gp15_mode), g_gp15_fixed_frequency, g_gp15_fixed_duty);
    printf("\nRun keys: w/1=WATER, b/2=BLOOD, a/3=AIR\n");
    printf("          r=RED, g=GREEN, t=AUTO, v=voltage, 0=stop\n");
    printf("Press Enter to start...\n");
    return MENU_STATE_SIMULATION;
}

menu_state page_simulation_execute(void) {
    input_read(global_menu.input, sizeof(global_menu.input));
    if (global_menu.input[0] == '0') {
        return MENU_STATE_MAIN;
    }
    
    printf("\n>>> SIMULATION RUNNING <<<\n");
    printf("Keys: w/1=WATER, b/2=BLOOD, a/3=AIR\n");
    printf("      r=RED, g=GREEN, t=AUTO, v=voltage, 0=stop\n");
    printf("Status: IN=GP17, OUT=GP16 (pass-through)\n\n");
    
#ifndef DESKTOP_TEST
    if (!g_pwm_reader_init) {
        g_pwm_reader = pwm_in_init(PWM_INPUT_PIN);
        g_pwm_reader_init = true;
    }
    
    // Initialize DAC outputs based on test settings
    if (g_sim_supervisor_enabled) {
        g_dac_supervisor = pwm_out_init(2);
        pwm_out_configure(&g_dac_supervisor, 10000, 41.0f);
        pwm_out_enable(&g_dac_supervisor);
    }
    
    if (g_sim_controller_enabled) {
        g_dac_controller = pwm_out_init(1);
        pwm_out_configure(&g_dac_controller, 10000, 41.0f);
        pwm_out_enable(&g_dac_controller);
    }
    
    f32 readings[3] = {0};
    for (i32 i = 0; i < 5; i++) {
        pwm_in_read_all(&g_pwm_reader, readings);
        sleep_ms(10);
    }

    led_color generated_led = (g_sim_led_mode == SIM_LED_GREEN) ? LED_GREEN : LED_RED;
    g_gp16_sim_led = generated_led;
    update_output_led();
    gpio_put(SIM_LED_PIN, (u32)generated_led);
    u32 last_led_toggle = time_us_32();
    
    if (g_pwm_init && g_pwm.pin == PWM_MIRROR_PIN) {
        pwm_out_disable(&g_pwm);
    }
    pwm_mirror_start();
    if (g_gp15_mode == GP15_MODE_ECHO) {
        pwm_mirror_update(readings[1], readings[2]);
    } else {
        pwm_mirror_apply(g_gp15_fixed_frequency, g_gp15_fixed_duty);
    }

    u32 last_status_print = time_us_32();
    sim_reset_pwm_filter();
    g_sim_running = true;
    while (true) {
        // Fast enough to follow the BLD, but print less often.
        sleep_ms(10);

        // Check for input
        int ch = getchar_timeout_us(0);
        if (ch >= 0) {
            char key = (char)ch;
            if (key == '0') {
                break;
            }
            if (sim_switch_medium_from_key(key)) {
                printf("\nMedium: %s\n", sim_medium_name(sim.medium));
                fflush(stdout);
            } else if (sim_switch_led_mode_from_key(key)) {
                printf("\nSim LED: %s\n", sim_led_mode_name(g_sim_led_mode));
                fflush(stdout);
            } else if (key == 'v' || key == 'V') {
                sim_voltage_override_menu();
            }
        }
        
        pwm_in_read_all(&g_pwm_reader, readings);
        if (g_gp15_mode == GP15_MODE_ECHO) {
            pwm_mirror_update(readings[1], readings[2]);
        } else {
            pwm_mirror_apply(g_gp15_fixed_frequency, g_gp15_fixed_duty);
        }

        f32 duty = sim_filter_pwm_duty(readings[2]);
        sim_set_pwm(duty * 100.0f);

        u32 now = time_us_32();
        if (g_sim_led_mode == SIM_LED_AUTO) {
            if (now - last_led_toggle >= 500000u) {
                last_led_toggle = now;
                generated_led = (generated_led == LED_RED) ? LED_GREEN : LED_RED;
            }
        } else {
            generated_led = (g_sim_led_mode == SIM_LED_RED) ? LED_RED : LED_GREEN;
            last_led_toggle = now;
        }
        g_gp16_sim_led = generated_led;
        gpio_put(SIM_LED_PIN, (u32)generated_led);
        update_output_led();

        gpio_set_irq_enabled(INPUT_LED, GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL, false);
        led_color dac_led = dac_source_led(generated_led);
        sim_set_led_color(dac_led);
        dac_levels levels = compute_dac_levels(dac_led);
        apply_dac_levels(&levels);
        gpio_set_irq_enabled(INPUT_LED, GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL, true);

        if (now - last_status_print >= 100000u) {
            last_status_print = now;
            led_color input_led = read_input_led();
            led_color output_led = read_output_led();
            f32 pwm_in_hz = (readings[1] > 0.0f) ? (1.0f / readings[1]) : 0.0f;
            f32 pwm_in_duty = readings[2] * 100.0f;
            b32 pwm_out_echo = (g_gp15_mode == GP15_MODE_ECHO);
            f32 pwm_out_hz = pwm_out_echo ? pwm_in_hz : (f32)g_gp15_fixed_frequency;
            f32 pwm_out_duty = pwm_out_echo ? pwm_in_duty : g_gp15_fixed_duty;

            printf("MED:%s | PWM:%.1f%%@%.0fHz | PWMOUT:%.1f%%@%.0fHz | IN:%s | OUT:%s | SUP:%.2fV(%5.1f%%) | CON:%.2fV(%5.1f%%)\r",
                   sim_medium_short_name(sim.medium),
                   pwm_in_duty, pwm_in_hz,
                   pwm_out_duty, pwm_out_hz,
                   (input_led == LED_RED) ? "RED " : "GREEN",
                   (output_led == LED_RED) ? "RED " : "GREEN",
                   levels.sup_voltage, levels.sup_duty,
                   levels.con_voltage, levels.con_duty);
            fflush(stdout);
        }
    }

    pwm_mirror_stop();
    g_sim_running = false;
    update_output_led();
    gpio_put(SIM_LED_PIN, 0);
    
    // Disable DAC outputs on exit
    if (g_sim_supervisor_enabled) {
        pwm_out_disable(&g_dac_supervisor);
    }
    if (g_sim_controller_enabled) {
        pwm_out_disable(&g_dac_controller);
    }
#else
    printf("Running simulation (desktop mode)...\n");
    for (i32 i = 0; i < 10; i++) {
        printf("Sim: %d\n", i);
        sleep_ms(100);
    }
#endif
    
    printf("\n\nSimulation stopped.\n");
    return MENU_STATE_MAIN;
}

menu_state page_simulation_fast_render(void) {
    printf("\n=== FAST SIMULATION TEST ===\n");
    printf("Generates RED/GREEN on GP18, forwards GP17 to GP16\n");
    printf("Medium: %s\n", sim_medium_name(sim.medium));
    printf("GP16: %s | DAC source: %s (menu 10)\n",
           gp16_mode_name(g_gp16_mode), sim_source_name(g_sim_source));
    printf("GP15: %s (fixed: %u Hz / %.1f %%)\n",
           gp15_mode_name(g_gp15_mode), g_gp15_fixed_frequency, g_gp15_fixed_duty);
    printf("With DAC output - tests real-time adaptation\n");
    printf("\nRun keys: w/1=WATER, b/2=BLOOD, a/3=AIR\n");
    printf("          r=RED, g=GREEN, t=AUTO, v=voltage, 0=stop\n");
    printf("Press Enter to start...\n");
    return MENU_STATE_SIMULATION_FAST;
}

menu_state page_simulation_fast_execute(void) {
    input_read(global_menu.input, sizeof(global_menu.input));
    if (global_menu.input[0] == '0') {
        return MENU_STATE_MAIN;
    }
    
    printf("\n>>> FAST SIMULATION RUNNING <<<\n");
    printf("Keys: w/1=WATER, b/2=BLOOD, a/3=AIR\n");
    printf("      r=RED, g=GREEN, t=AUTO, v=voltage, 0=stop\n");
    printf("Status: IN=GP17, OUT=GP16 (pass-through)\n");
    printf("Runs for 2 minutes or press 0 to stop\n\n");
    
#ifndef DESKTOP_TEST
    if (!g_pwm_reader_init) {
        g_pwm_reader = pwm_in_init(PWM_INPUT_PIN);
        g_pwm_reader_init = true;
    }
    
    // Initialize DAC outputs based on test settings
    if (g_sim_supervisor_enabled) {
        g_dac_supervisor = pwm_out_init(2);
        pwm_out_configure(&g_dac_supervisor, 10000, 41.0f);
        pwm_out_enable(&g_dac_supervisor);
    }
    
    if (g_sim_controller_enabled) {
        g_dac_controller = pwm_out_init(1);
        pwm_out_configure(&g_dac_controller, 10000, 41.0f);
        pwm_out_enable(&g_dac_controller);
    }
    
    f32 readings[3] = {0};
    for (i32 i = 0; i < 5; i++) {
        pwm_in_read_all(&g_pwm_reader, readings);
        sleep_ms(10);
    }

    led_color generated_led = (g_sim_led_mode == SIM_LED_GREEN) ? LED_GREEN : LED_RED;
    g_gp16_sim_led = generated_led;
    update_output_led();
    gpio_put(SIM_LED_PIN, (u32)generated_led);
    u32 last_led_toggle = time_us_32();
    
    u32 timeout = time_us_32() + 120000000; // 2 minutes
    if (g_pwm_init && g_pwm.pin == PWM_MIRROR_PIN) {
        pwm_out_disable(&g_pwm);
    }
    pwm_mirror_start();
    if (g_gp15_mode == GP15_MODE_ECHO) {
        pwm_mirror_update(readings[1], readings[2]);
    } else {
        pwm_mirror_apply(g_gp15_fixed_frequency, g_gp15_fixed_duty);
    }

    u32 last_status_print = time_us_32();
    sim_reset_pwm_filter();
    g_sim_running = true;
    while (time_us_32() < timeout) {
        // Fast control loop; print at ~20 Hz.
        sleep_ms(10);

        // Check for exit key / medium switch
        int ch = getchar_timeout_us(0);
        if (ch >= 0) {
            char key = (char)ch;
            if (key == '0') {
                break;
            }
            if (sim_switch_medium_from_key(key)) {
                printf("\nMedium: %s\n", sim_medium_name(sim.medium));
                fflush(stdout);
            } else if (sim_switch_led_mode_from_key(key)) {
                printf("\nSim LED: %s\n", sim_led_mode_name(g_sim_led_mode));
                fflush(stdout);
            } else if (key == 'v' || key == 'V') {
                sim_voltage_override_menu();
            }
        }
        
        pwm_in_read_all(&g_pwm_reader, readings);
        if (g_gp15_mode == GP15_MODE_ECHO) {
            pwm_mirror_update(readings[1], readings[2]);
        } else {
            pwm_mirror_apply(g_gp15_fixed_frequency, g_gp15_fixed_duty);
        }

        f32 duty = sim_filter_pwm_duty(readings[2]);
        sim_set_pwm(duty * 100.0f);

        u32 now = time_us_32();
        if (g_sim_led_mode == SIM_LED_AUTO) {
            if (now - last_led_toggle >= 500000u) {
                last_led_toggle = now;
                generated_led = (generated_led == LED_RED) ? LED_GREEN : LED_RED;
            }
        } else {
            generated_led = (g_sim_led_mode == SIM_LED_RED) ? LED_RED : LED_GREEN;
            last_led_toggle = now;
        }
        g_gp16_sim_led = generated_led;
        gpio_put(SIM_LED_PIN, (u32)generated_led);
        update_output_led();

        gpio_set_irq_enabled(INPUT_LED, GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL, false);
        led_color dac_led = dac_source_led(generated_led);
        sim_set_led_color(dac_led);
        dac_levels levels = compute_dac_levels(dac_led);
        apply_dac_levels(&levels);
        gpio_set_irq_enabled(INPUT_LED, GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL, true);

        if (now - last_status_print >= 50000u) {
            last_status_print = now;
            led_color input_led = read_input_led();
            led_color output_led = read_output_led();
            f32 pwm_in_hz = (readings[1] > 0.0f) ? (1.0f / readings[1]) : 0.0f;
            f32 pwm_in_duty = readings[2] * 100.0f;
            b32 pwm_out_echo = (g_gp15_mode == GP15_MODE_ECHO);
            f32 pwm_out_hz = pwm_out_echo ? pwm_in_hz : (f32)g_gp15_fixed_frequency;
            f32 pwm_out_duty = pwm_out_echo ? pwm_in_duty : g_gp15_fixed_duty;

            printf("MED:%s | PWM:%.1f%%@%.0fHz | PWMOUT:%.1f%%@%.0fHz | IN:%s | OUT:%s | SUP:%.2fV(%5.1f%%) | CON:%.2fV(%5.1f%%)\r",
                   sim_medium_short_name(sim.medium),
                   pwm_in_duty, pwm_in_hz,
                   pwm_out_duty, pwm_out_hz,
                   (input_led == LED_RED) ? "RED " : "GREEN",
                   (output_led == LED_RED) ? "RED " : "GREEN",
                   levels.sup_voltage, levels.sup_duty,
                   levels.con_voltage, levels.con_duty);
            fflush(stdout);
        }
        
        // Check for exit (optional - currently disabled in C++ version)
        // if (gpio_get(PWM_INPUT_PIN) == 0) break;
    }

    pwm_mirror_stop();
    g_sim_running = false;
    update_output_led();
    gpio_put(SIM_LED_PIN, 0);
    
    // Disable DAC outputs on exit
    if (g_sim_supervisor_enabled) {
        pwm_out_disable(&g_dac_supervisor);
    }
    if (g_sim_controller_enabled) {
        pwm_out_disable(&g_dac_controller);
    }
#else
    printf("Running fast simulation (desktop mode)...\n");
    for (i32 i = 0; i < 50; i++) {
        printf("Fast sim: %d\n", i);
        sleep_ms(50);
    }
#endif
    
    printf("\n\nFast simulation stopped.\n");
    return MENU_STATE_MAIN;
}

menu_state page_sim_test_render(void) {
    printf("\n=== SIMULATION TEST CONFIG ===\n");
    printf("Medium: %s\n", sim_medium_name(sim.medium));
    printf("Current: ");
    if (g_sim_test == SIM_TEST_SAME) printf("Both same");
    else if (g_sim_test == SIM_TEST_SUP_OFFSET) printf("Supervisor +%.1fV", g_sim_offset);
    else if (g_sim_test == SIM_TEST_CON_OFFSET) printf("Controller +%.1fV", g_sim_offset);
    else if (g_sim_test == SIM_TEST_SUP_ONLY) printf("Supervisor only");
    else if (g_sim_test == SIM_TEST_CON_ONLY) printf("Controller only");
    printf("\n");
    printf("Offset: %.1fV | Supervisor: %s | Controller: %s\n",
           g_sim_offset,
           g_sim_supervisor_enabled ? "ON" : "OFF",
           g_sim_controller_enabled ? "ON" : "OFF");
    printf("\n1: Both same (basic)\n");
    printf("2: Supervisor +%.1fV offset\n", g_sim_offset);
    printf("3: Controller +%.1fV offset\n", g_sim_offset);
    printf("4: Supervisor only\n");
    printf("5: Controller only\n");
    printf("6: Set offset (current: %.1fV)\n", g_sim_offset);
    printf("7: Set medium (0=WATER, 1=BLOOD, 2=AIR)\n");
    printf("8: Run Simulation\n");
    printf("0: Back\nSelect option: ");
    return MENU_STATE_SIM_TEST;
}

menu_state page_sim_test_execute(void) {
    input_read(global_menu.input, sizeof(global_menu.input));
    i32 choice = input_parse_int(global_menu.input);
    
    switch (choice) {
        case 1:
            g_sim_test = SIM_TEST_SAME;
            g_sim_supervisor_enabled = true;
            g_sim_controller_enabled = true;
            printf("Set to: Both same\n");
            break;
        case 2:
            g_sim_test = SIM_TEST_SUP_OFFSET;
            g_sim_supervisor_enabled = true;
            g_sim_controller_enabled = true;
            printf("Set to: Supervisor +%.1fV offset\n", g_sim_offset);
            break;
        case 3:
            g_sim_test = SIM_TEST_CON_OFFSET;
            g_sim_supervisor_enabled = true;
            g_sim_controller_enabled = true;
            printf("Set to: Controller +%.1fV offset\n", g_sim_offset);
            break;
        case 4:
            g_sim_test = SIM_TEST_SUP_ONLY;
            g_sim_supervisor_enabled = true;
            g_sim_controller_enabled = false;
            printf("Set to: Supervisor only\n");
            break;
        case 5:
            g_sim_test = SIM_TEST_CON_ONLY;
            g_sim_supervisor_enabled = false;
            g_sim_controller_enabled = true;
            printf("Set to: Controller only\n");
            break;
        case 6:
            printf("Enter offset (0.1 - 2.0V): ");
            input_read(global_menu.input, sizeof(global_menu.input));
            g_sim_offset = input_parse_float(global_menu.input);
            if (g_sim_offset < 0.1f) g_sim_offset = 0.1f;
            if (g_sim_offset > 2.0f) g_sim_offset = 2.0f;
            printf("Offset set to %.1fV\n", g_sim_offset);
            break;
        case 7: {
            printf("Medium (0=WATER, 1=BLOOD, 2=AIR): ");
            input_read(global_menu.input, sizeof(global_menu.input));
            i32 medium = input_parse_int(global_menu.input);
            if (medium >= 0 && medium <= 2) {
                sim_set_medium((medium_type)medium);
                printf("Medium set to %s\n", sim_medium_name(sim.medium));
            } else {
                printf("Invalid medium.\n");
            }
            break;
        }
        case 8:
            return MENU_STATE_SIMULATION;
        case 0:
            return MENU_STATE_MAIN;
        default:
            printf("Invalid option.\n");
            break;
    }
#ifndef DESKTOP_TEST
    sleep_ms(300);
#endif
    return MENU_STATE_SIM_TEST;
}

menu_state page_gp16_mode_render(void) {
    printf("\n=== GP16 MODE / DAC SOURCE ===\n");
    printf("GP16: %s\n", gp16_mode_name(g_gp16_mode));
    printf("DAC source: %s\n", sim_source_name(g_sim_source));
    printf("GP15: %s (fixed: %u Hz / %.1f %%)\n",
           gp15_mode_name(g_gp15_mode), g_gp15_fixed_frequency, g_gp15_fixed_duty);
    printf("\n1: GP16 = PASS (follows GP17)\n");
    printf("2: GP16 = RED (fixed)\n");
    printf("3: GP16 = GREEN (fixed)\n");
    printf("4: GP16 = SIM (follows GP18)\n");
    printf("5: DAC source = SIM (GP18)\n");
    printf("6: DAC source = INPUT (GP17)\n");
    printf("7: DAC source = OUTPUT (GP16)\n");
    printf("8: GP15 = ECHO (GP14 measured PWM)\n");
    printf("9: GP15 = CUSTOM (fixed settings below)\n");
    printf("10: Set GP15 fixed frequency (current: %u Hz)\n", g_gp15_fixed_frequency);
    printf("11: Set GP15 fixed duty (current: %.1f %%)\n", g_gp15_fixed_duty);
    printf("0: Back\nSelect option: ");
    return MENU_STATE_GP16_MODE;
}

menu_state page_gp16_mode_execute(void) {
    input_read(global_menu.input, sizeof(global_menu.input));
    i32 choice = input_parse_int(global_menu.input);

    switch (choice) {
        case 1: g_gp16_mode = GP16_MODE_PASS; break;
        case 2: g_gp16_mode = GP16_MODE_RED; break;
        case 3: g_gp16_mode = GP16_MODE_GREEN; break;
        case 4: g_gp16_mode = GP16_MODE_SIM; break;
        case 5: g_sim_source = SIM_SOURCE_SIM; break;
        case 6: g_sim_source = SIM_SOURCE_INPUT; break;
        case 7: g_sim_source = SIM_SOURCE_OUTPUT; break;
        case 8: g_gp15_mode = GP15_MODE_ECHO; break;
        case 9: g_gp15_mode = GP15_MODE_FIXED; break;
        case 10:
            printf("GP15 fixed frequency Hz (1-125000000): ");
            input_read(global_menu.input, sizeof(global_menu.input));
            g_gp15_fixed_frequency = (u32)input_parse_int(global_menu.input);
            if (g_gp15_fixed_frequency < 1) g_gp15_fixed_frequency = 1;
            if (g_gp15_fixed_frequency > 125000000) g_gp15_fixed_frequency = 125000000;
            break;
        case 11:
            printf("GP15 fixed duty %% (0.0-100.0): ");
            input_read(global_menu.input, sizeof(global_menu.input));
            g_gp15_fixed_duty = input_parse_float(global_menu.input);
            if (g_gp15_fixed_duty < 0.0f) g_gp15_fixed_duty = 0.0f;
            if (g_gp15_fixed_duty > 100.0f) g_gp15_fixed_duty = 100.0f;
            break;
        case 0: return MENU_STATE_MAIN;
        default: printf("Invalid option.\n"); break;
    }
#ifndef DESKTOP_TEST
    update_output_led();
#endif
    printf("GP16: %s | DAC source: %s\n",
           gp16_mode_name(g_gp16_mode), sim_source_name(g_sim_source));
    printf("GP15: %s (fixed: %u Hz / %.1f %%)\n",
           gp15_mode_name(g_gp15_mode), g_gp15_fixed_frequency, g_gp15_fixed_duty);
#ifndef DESKTOP_TEST
    sleep_ms(300);
#endif
    return MENU_STATE_GP16_MODE;
}

menu_state page_pwm_config_render(void) {
    printf("\n=== PWM CONFIGURATION ===\n");
    printf(" Pin:        GPIO%u\n", g_pwm.pin);
    printf(" Frequency:  %u Hz\n", g_pwm.frequency);
    printf(" Duty Cycle: %.4f%%\n", g_pwm.duty_cycle);
    printf(" Status:     %s\n", g_pwm.enabled ? "ENABLED" : "DISABLED");
    printf("\n1: Set Pin\n2: Set Frequency\n3: Set Duty Cycle\n4: Enable\n5: Disable\n0: Back\nSelect option: ");
    return MENU_STATE_PWM_CONFIG;
}

menu_state page_pwm_config_execute(void) {
    input_read(global_menu.input, sizeof(global_menu.input));
    i32 choice = input_parse_int(global_menu.input);
    
    switch (choice) {
        case 1:
            printf("Enter GPIO pin (0-29): ");
            input_read(global_menu.input, sizeof(global_menu.input));
            g_pwm.pin = (u32)input_parse_int(global_menu.input);
            printf("PWM pin set to GPIO%u\n", g_pwm.pin);
            break;
        case 2:
            printf("Enter frequency Hz (1-125000000): ");
            input_read(global_menu.input, sizeof(global_menu.input));
            g_pwm.frequency = (u32)input_parse_int(global_menu.input);
            pwm_out_configure(&g_pwm, g_pwm.frequency, g_pwm.duty_cycle);
            break;
        case 3:
            printf("Enter duty cycle (0.0%% - 100.0%%): ");
            input_read(global_menu.input, sizeof(global_menu.input));
            g_pwm.duty_cycle = input_parse_float(global_menu.input);
            pwm_out_configure(&g_pwm, g_pwm.frequency, g_pwm.duty_cycle);
            break;
        case 4:
            if (!g_pwm_init) {
                u32 saved_freq = g_pwm.frequency;
                f32 saved_duty = g_pwm.duty_cycle;
                g_pwm = pwm_out_init(g_pwm.pin);
                g_pwm.frequency = saved_freq;
                g_pwm.duty_cycle = saved_duty;
                g_pwm_init = true;
                pwm_out_configure(&g_pwm, g_pwm.frequency, g_pwm.duty_cycle);
            }
            pwm_out_enable(&g_pwm);
            printf("PWM enabled.\n");
            break;
        case 5:
            pwm_out_disable(&g_pwm);
            printf("PWM disabled.\n");
            break;
        case 0:
            return MENU_STATE_MAIN;
        default:
            printf("Invalid option.\n");
            break;
    }
#ifndef DESKTOP_TEST
    sleep_ms(300);
#endif
    return MENU_STATE_PWM_CONFIG;
}

menu_state page_pwm_measure_render(void) {
    printf("\n=== PWM MEASUREMENT (pin %d, 20 samples) ===\n", PWM_INPUT_PIN);
    return MENU_STATE_PWM_MEASURE;
}

menu_state page_pwm_measure_execute(void) {
#ifndef DESKTOP_TEST
    static i32 sample_count = 0;
    
    if (sample_count == 0) {
        g_pwm_reader = pwm_in_init(PWM_INPUT_PIN);
    }
    
    f32 readings[3] = {0};
    pwm_in_read_all(&g_pwm_reader, readings);
    printf("pw=%.8f\tp=%.8f\tdc=%.8f\n", readings[0], readings[1], readings[2]);
    
    sample_count++;
    if (sample_count >= 20) {
        sample_count = 0;
        return MENU_STATE_MAIN;
    }
    
    sleep_ms(100);
    return MENU_STATE_PWM_MEASURE;
#else
    printf("PWM reading: 0.00040000\t0.00100000\t0.40000000\n");
    return MENU_STATE_MAIN;
#endif
}

menu_state page_dac_supervisor_render(void) {
    printf("\n=== DAC supervisor (10kHz, %.1f%%, enabled) ===\n", g_dac_supervisor.duty_cycle);
    printf("+: Increase duty +5%%\n");
    printf("-: Decrease duty -5%%\n");
    printf("0: Back to main\n");
    printf("Current duty: %.1f%%\n", g_dac_supervisor.duty_cycle);
    printf("Select option: ");
    return MENU_STATE_DAC_SUPERVISOR;
}

menu_state page_dac_supervisor_execute(void) {
#ifndef DESKTOP_TEST
    if (!g_dac_supervisor_init) {
        g_dac_supervisor = pwm_out_init(2);
        pwm_out_configure(&g_dac_supervisor, 10000, 41.0f);
        
        u32 led_val = gpio_get(INPUT_LED);
        if (led_val == 1) {
            pwm_out_configure(&g_dac_supervisor, 10000, 30.0f);
        }
        
        pwm_out_enable(&g_dac_supervisor);
        g_dac_supervisor_init = true;
    }
    
    input_read(global_menu.input, sizeof(global_menu.input));
    char cmd = global_menu.input[0];
    
    if (cmd == '+') {
        f32 new_duty = g_dac_supervisor.duty_cycle + 5.0f;
        if (new_duty > 100.0f) new_duty = 100.0f;
        pwm_out_set_duty(&g_dac_supervisor, new_duty);
        // Re-enable to ensure it actually outputs
        if (!g_dac_supervisor.enabled) {
            pwm_out_enable(&g_dac_supervisor);
        }
    } else if (cmd == '-') {
        f32 new_duty = g_dac_supervisor.duty_cycle - 5.0f;
        if (new_duty < 0.0f) new_duty = 0.0f;
        pwm_out_set_duty(&g_dac_supervisor, new_duty);
        if (!g_dac_supervisor.enabled) {
            pwm_out_enable(&g_dac_supervisor);
        }
    } else if (cmd == '0') {
        return MENU_STATE_MAIN;
    }
    
    sleep_ms(300);
#endif
    return MENU_STATE_DAC_SUPERVISOR;
}

menu_state page_dac_controller_render(void) {
    printf("\n=== DAC controller (10kHz, %.1f%%, enabled) ===\n", g_dac_controller.duty_cycle);
    printf("+: Increase duty +5%%\n");
    printf("-: Decrease duty -5%%\n");
    printf("0: Back to main\n");
    printf("Current duty: %.1f%%\n", g_dac_controller.duty_cycle);
    printf("Select option: ");
    return MENU_STATE_DAC_CONTROLLER;
}

menu_state page_dac_controller_execute(void) {
#ifndef DESKTOP_TEST
    if (!g_dac_controller_init) {
        g_dac_controller = pwm_out_init(1);
        pwm_out_configure(&g_dac_controller, 10000, 41.0f);
        
        u32 led_val = gpio_get(INPUT_LED);
        if (led_val == 1) {
            pwm_out_configure(&g_dac_controller, 10000, 30.0f);
        }
        
        pwm_out_enable(&g_dac_controller);
        g_dac_controller_init = true;
    }
    
    input_read(global_menu.input, sizeof(global_menu.input));
    char cmd = global_menu.input[0];
    
    if (cmd == '+') {
        f32 new_duty = g_dac_controller.duty_cycle + 5.0f;
        if (new_duty > 100.0f) new_duty = 100.0f;
        pwm_out_set_duty(&g_dac_controller, new_duty);
        if (!g_dac_controller.enabled) {
            pwm_out_enable(&g_dac_controller);
        }
    } else if (cmd == '-') {
        f32 new_duty = g_dac_controller.duty_cycle - 5.0f;
        if (new_duty < 0.0f) new_duty = 0.0f;
        pwm_out_set_duty(&g_dac_controller, new_duty);
        if (!g_dac_controller.enabled) {
            pwm_out_enable(&g_dac_controller);
        }
    } else if (cmd == '0') {
        return MENU_STATE_MAIN;
    }
    
    sleep_ms(300);
#endif
    return MENU_STATE_DAC_CONTROLLER;
}

static void dac_set_voltage(pwm_out *dac, b32 *initialized, u32 pin, f32 voltage) {
    if (voltage < 0.0f) voltage = 0.0f;
    if (voltage > 3.3f) voltage = 3.3f;

    f32 duty = sim_voltage_to_duty_cycle(voltage);

    if (!*initialized) {
        *dac = pwm_out_init(pin);
        *initialized = true;
    }

    pwm_out_configure(dac, 10000, duty);
    if (!dac->enabled) {
        pwm_out_enable(dac);
    }
}

menu_state page_dac_set_voltage_render(void) {
    printf("\n=== SET DAC OUTPUT VOLTAGES ===\n");
    printf(" Supervisor: %.2f V setpoint | duty %5.1f%% | %s\n",
           g_dac_supervisor_setpoint,
           g_dac_supervisor.duty_cycle,
           g_dac_supervisor.enabled ? "ON" : "OFF");
    printf(" Controller: %.2f V setpoint | duty %5.1f%% | %s\n",
           g_dac_controller_setpoint,
           g_dac_controller.duty_cycle,
           g_dac_controller.enabled ? "ON" : "OFF");
    printf("\n1: Set supervisor voltage (0.0 - 3.3 V)\n");
    printf("2: Set controller voltage (0.0 - 3.3 V)\n");
    printf("3: Disable both outputs\n");
    printf("0: Back to main (outputs stay on)\n");
    printf("Pins: supervisor=GPIO2, controller=GPIO1 (10 kHz PWM)\n");
    printf("Select option: ");
    return MENU_STATE_DAC_SET_VOLTAGE;
}

menu_state page_dac_set_voltage_execute(void) {
    input_read(global_menu.input, sizeof(global_menu.input));
    i32 choice = input_parse_int(global_menu.input);

    switch (choice) {
        case 1: {
            printf("Supervisor voltage (0.0 - 3.3 V): ");
            input_read(global_menu.input, sizeof(global_menu.input));
            f32 voltage = input_parse_float(global_menu.input);
            if (voltage < 0.0f) voltage = 0.0f;
            if (voltage > 3.3f) voltage = 3.3f;

            g_dac_supervisor_setpoint = voltage;
            dac_set_voltage(&g_dac_supervisor, &g_dac_supervisor_init, 2, voltage);
            printf("Supervisor set to %.2f V (duty %.1f%%)\n", voltage, g_dac_supervisor.duty_cycle);
            break;
        }
        case 2: {
            printf("Controller voltage (0.0 - 3.3 V): ");
            input_read(global_menu.input, sizeof(global_menu.input));
            f32 voltage = input_parse_float(global_menu.input);
            if (voltage < 0.0f) voltage = 0.0f;
            if (voltage > 3.3f) voltage = 3.3f;

            g_dac_controller_setpoint = voltage;
            dac_set_voltage(&g_dac_controller, &g_dac_controller_init, 1, voltage);
            printf("Controller set to %.2f V (duty %.1f%%)\n", voltage, g_dac_controller.duty_cycle);
            break;
        }
        case 3:
            pwm_out_disable(&g_dac_supervisor);
            pwm_out_disable(&g_dac_controller);
            printf("Both DAC outputs disabled.\n");
            break;
        case 0:
            return MENU_STATE_MAIN;
        default:
            printf("Invalid option.\n");
            break;
    }

#ifndef DESKTOP_TEST
    sleep_ms(300);
#endif
    return MENU_STATE_DAC_SET_VOLTAGE;
}

//
// Pico init
//

void init_pico() {
    stdio_init_all();
    sleep_ms(2000);
    
    gpio_init(LED_PIN);
    gpio_set_dir(LED_PIN, GPIO_OUT);
    gpio_put(LED_PIN, 1);
    
    gpio_init(INPUT_LED);
    gpio_set_dir(INPUT_LED, GPIO_IN);
    
    gpio_init(OUTPUT_LED);
    gpio_set_dir(OUTPUT_LED, GPIO_OUT);

    gpio_init(SIM_LED_PIN);
    gpio_set_dir(SIM_LED_PIN, GPIO_OUT);
    
    g_sim_running = false;
    update_output_led();
    gpio_put(SIM_LED_PIN, 0);

    gpio_set_irq_enabled_with_callback(INPUT_LED,
                                       GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL,
                                       true,
                                       &input_led_irq);
}

//
// Main
//

int main(void) {
#ifndef DESKTOP_TEST
    init_pico();
#endif
    
    menu_init();
    
    g_pwm = (pwm_out){ .pin = 15, .frequency = 10000, .duty_cycle = 41.0f };
    
#ifndef DESKTOP_TEST
    // Initialize DAC outputs at startup (not enabled yet)
    g_dac_supervisor = pwm_out_init(2);
    g_dac_controller = pwm_out_init(1);
#endif
    
    while (1) {
        menu_state state = menu_get_state(&global_menu);
        
        // Call render function for current state
        switch (state) {
            case MENU_STATE_MAIN:     page_main_render(); break;
            case MENU_STATE_CHECK_LED: page_check_led_render(); break;
            case MENU_STATE_SET_LED: page_set_led_render(); break;
            case MENU_STATE_SIMULATION: page_simulation_render(); break;
            case MENU_STATE_PWM_CONFIG: page_pwm_config_render(); break;
            case MENU_STATE_PWM_MEASURE: page_pwm_measure_render(); break;
            case MENU_STATE_DAC_SUPERVISOR: page_dac_supervisor_render(); break;
            case MENU_STATE_DAC_CONTROLLER: page_dac_controller_render(); break;
            case MENU_STATE_SIMULATION_FAST: page_simulation_fast_render(); break;
            case MENU_STATE_SIM_TEST: page_sim_test_render(); break;
            case MENU_STATE_DAC_SET_VOLTAGE: page_dac_set_voltage_render(); break;
            case MENU_STATE_GP16_MODE: page_gp16_mode_render(); break;
            default: break;
        }
        
        // Execute based on state
        menu_state next_state = menu_run();
        menu_set_state(&global_menu, next_state);
    }
    
    return 0;
}