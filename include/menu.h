#pragma once

#include "std.h"
#include "test_device.h"

//
// Menu System - simple state machine with function pointers
//

#define INPUT_BUFFER_SIZE 128
#define MAX_PAGES 16

typedef u32 menu_state;

enum {
    MENU_STATE_MAIN = 0,
    MENU_STATE_CHECK_LED = 1,
    MENU_STATE_SET_LED = 2,
    MENU_STATE_SIMULATION = 3,
    MENU_STATE_PWM_CONFIG = 4,
    MENU_STATE_PWM_MEASURE = 5,
    MENU_STATE_DAC_SUPERVISOR = 6,
    MENU_STATE_DAC_CONTROLLER = 7,
    MENU_STATE_SIM_TEST = 8,
    MENU_STATE_SIMULATION_FAST = 9,
    MENU_STATE_DAC_SET_VOLTAGE = 10,
    MENU_STATE_GP16_MODE = 11,
};

typedef struct {
    menu_state (*render)(void);
    menu_state (*execute)(void);
} menu_page;

typedef struct {
    char input[INPUT_BUFFER_SIZE];
    menu_state state;
    menu_state return_state;
    menu_page pages[MAX_PAGES];
    u32 page_count;
} menu;

static menu global_menu = {0};

static void input_read(char *buf, u32 buf_size) {
    i32 count = 0;
    memset(buf, 0, buf_size);
    
    while (true) {
        i32 ch = getchar();
        if (ch == '\n' || ch == '\r') break;
        if ((ch == '\b' || ch == 127) && count > 0) {
            count--;
            printf("\b \b");
            continue;
        }
        if (count < (i32)buf_size - 1) {
            putchar(ch);
            buf[count++] = (char)ch;
        }
    }
    buf[count] = '\0';
    printf("\n");
}

static i32 input_parse_int(const char *buf) {
    if (!buf || buf[0] == '\0') return 0;
    b32 negative = (buf[0] == '-');
    i32 result = 0;
    for (i32 i = negative ? 1 : 0; buf[i] != '\0'; i++) {
        if (buf[i] >= '0' && buf[i] <= '9') {
            result = result * 10 + (buf[i] - '0');
        }
    }
    return negative ? -result : result;
}

static f32 input_parse_float(const char *buf) {
    if (!buf || buf[0] == '\0') return 0.0f;

    // Accept both '.' and ',' as the decimal separator.
    char tmp[INPUT_BUFFER_SIZE];
    u32 i = 0;
    for (; buf[i] != '\0' && i < sizeof(tmp) - 1; i++) {
        tmp[i] = (buf[i] == ',') ? '.' : buf[i];
    }
    tmp[i] = '\0';

    return (f32)atof(tmp);
}

static void menu_register(menu *m, menu_state (*render)(void), menu_state (*execute)(void)) {
    if (m->page_count < MAX_PAGES) {
        m->pages[m->page_count].render = render;
        m->pages[m->page_count].execute = execute;
        m->page_count++;
    }
}

static menu_page *menu_find_page(menu *m, menu_state state) {
    for (u32 i = 0; i < m->page_count; i++) {
        // We store state in a simple way - each page handles one state
        // For simplicity, we'll dispatch based on state value
    }
    return 0;
}

static void menu_set_state(menu *m, menu_state new_state) {
    m->state = new_state;
}

static menu_state menu_get_state(menu *m) {
    return m->state;
}

static void menu_change_state(menu *m, menu_state new_state) {
    m->return_state = m->state;
    m->state = new_state;
}

static void menu_go_back(menu *m) {
    m->state = m->return_state;
    if (m->state == 0) m->state = MENU_STATE_MAIN;
}

//
// Page Implementations - external definitions
//

// Forward declarations - implemented in main.c
menu_state page_main_render(void);
menu_state page_main_execute(void);

menu_state page_check_led_render(void);
menu_state page_check_led_execute(void);

menu_state page_set_led_render(void);
menu_state page_set_led_execute(void);

menu_state page_simulation_render(void);
menu_state page_simulation_execute(void);

menu_state page_pwm_config_render(void);
menu_state page_pwm_config_execute(void);

menu_state page_pwm_measure_render(void);
menu_state page_pwm_measure_execute(void);

menu_state page_dac_supervisor_render(void);
menu_state page_dac_supervisor_execute(void);

menu_state page_dac_controller_render(void);
menu_state page_dac_controller_execute(void);

menu_state page_dac_set_voltage_render(void);
menu_state page_dac_set_voltage_execute(void);

menu_state page_simulation_fast_render(void);
menu_state page_simulation_fast_execute(void);

menu_state page_sim_test_render(void);
menu_state page_sim_test_execute(void);

menu_state page_gp16_mode_render(void);
menu_state page_gp16_mode_execute(void);

static void menu_init(void) {
    global_menu.state = MENU_STATE_MAIN;
    global_menu.return_state = MENU_STATE_MAIN;
    global_menu.page_count = 0;
    
    menu_register(&global_menu, page_main_render, page_main_execute);
    menu_register(&global_menu, page_check_led_render, page_check_led_execute);
    menu_register(&global_menu, page_set_led_render, page_set_led_execute);
    menu_register(&global_menu, page_simulation_render, page_simulation_execute);
    menu_register(&global_menu, page_pwm_config_render, page_pwm_config_execute);
    menu_register(&global_menu, page_pwm_measure_render, page_pwm_measure_execute);
    menu_register(&global_menu, page_dac_supervisor_render, page_dac_supervisor_execute);
    menu_register(&global_menu, page_dac_controller_render, page_dac_controller_execute);
    menu_register(&global_menu, page_simulation_fast_render, page_simulation_fast_execute);
    menu_register(&global_menu, page_sim_test_render, page_sim_test_execute);
    menu_register(&global_menu, page_dac_set_voltage_render, page_dac_set_voltage_execute);
    menu_register(&global_menu, page_gp16_mode_render, page_gp16_mode_execute);
}

static menu_state menu_run(void) {
    menu_state state = global_menu.state;
    
    // Dispatch to appropriate page
    switch (state) {
        case MENU_STATE_MAIN: return global_menu.pages[0].execute();
        case MENU_STATE_CHECK_LED: return global_menu.pages[1].execute();
        case MENU_STATE_SET_LED: return global_menu.pages[2].execute();
        case MENU_STATE_SIMULATION: return global_menu.pages[3].execute();
        case MENU_STATE_PWM_CONFIG: return global_menu.pages[4].execute();
        case MENU_STATE_PWM_MEASURE: return global_menu.pages[5].execute();
        case MENU_STATE_DAC_SUPERVISOR: return global_menu.pages[6].execute();
        case MENU_STATE_DAC_CONTROLLER: return global_menu.pages[7].execute();
        case MENU_STATE_SIMULATION_FAST: return global_menu.pages[8].execute();
        case MENU_STATE_SIM_TEST: return global_menu.pages[9].execute();
        case MENU_STATE_DAC_SET_VOLTAGE: return global_menu.pages[10].execute();
        case MENU_STATE_GP16_MODE: return global_menu.pages[11].execute();
        default: return MENU_STATE_MAIN;
    }
}