#pragma once
#include "test_device.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define INPUT_BUF_SIZE 128
#define MAX_ITEM 16

typedef enum {
    MENU_STATE_MAIN = 0,
    MENU_STATE_TEST = 1,
} MenuState;

typedef struct menu menu;
typedef struct func func;

typedef struct {
    u32 id;
    func* item;
} menu_item;

typedef struct {
    char input_buf[INPUT_BUF_SIZE];
    test_device* device;
} menu_context;

struct menu {
    menu_context *ctx;
    MenuState state;
    menu_item* items[MAX_ITEM];
    i8 item_count;
};

struct func {
    MenuState (*render)(menu *self);
    MenuState (*execute)(menu *self);
};

inline void input_read(char *buf, u16 buf_size) {
  int count = 0;
  memset(buf, 0, buf_size);
  while (true) {
    i32 ch = getchar();
    if (ch == '\n' || ch == '\r')
      break;
    if ((ch == '\b' || ch == 127) && count > 0) {
      count--;
      printf("\b \b");
      continue;
    }
    if (count < (i32)(buf_size) - 1) {
      putchar(ch);
      buf[count++] = (char)(ch);
    }
  }
  buf[count] = '\0';
  printf("\n");
}

inline i32 input_parse_int(const char *buf) {
  if (!buf || buf[0] == '\0') {
    return 0;
  }
  b32 negative = (buf[0] == '-');
  i32 result = 0;
  for (int i = negative ? 1 : 0; buf[i] != '\0'; i++) {
    if (buf[i] >= '0' && buf[i] <= '9') {
      result = result * 10 + (buf[i] - '0');
    }
  }
  return negative ? -result : result;
}

inline float input_parse_float(const char *buf) {
  return (!buf || buf[0] == '\0') ? 0.0f : (f32)(atof(buf));
}

//mem_arena* menu_arena = arena_create(KByte(1));

menu_context menu_context_init(test_device* dev) {
    return (menu_context) {
        .input_buf = {0},
        .device = dev,
    };
}

void menu_context_prompt(menu_context* ctx, const char *message) {
    printf("%s", message);
    input_read(ctx->input_buf, sizeof(ctx->input_buf));
}

int32_t input_as_int(menu_context* ctx) { return input_parse_int(ctx->input_buf); }
float input_as_float(menu_context* ctx) { return input_parse_float(ctx->input_buf); }

menu menu_init(menu_context *ctx) {
    menu result = {0};
    result.ctx = ctx;
    result.item_count = 0;
    result.state = MENU_STATE_MAIN;
    return result;
}

void menu_register_item(menu* m, menu_item* mi) {
  if (m->item_count < MAX_ITEM)
    m->items[m->item_count++] = mi;
}

MenuState input_convert_to_menustate(menu* m, uint32_t input) {
    MenuState id = (MenuState)input;
    for (int i = 0; i < m->item_count; i++) {
      if (m->items[i]->id == id) {
        return id;
      }
    }
    return MENU_STATE_MAIN;
}

void menu_hange_state(menu *m, MenuState new_state) { m->state = new_state; }
MenuState get_menu_state(menu *m) { return m->state; }

void menu_read_user_input(menu *m) {
  input_read(m->ctx->input_buf, sizeof(m->ctx->input_buf));
}

void menu_render(menu* m, u32 id) {
  if (!m){
    return;
  }
  for (int i = 0; i < m->item_count; ++i) {
    if (m->items[i]->id == id) {
      m->items[i]->item->render(m);
    }
  }
}

bool menu_handle_current_state(menu* m, u32 id) {
  if(!m) {
    return false;
  }
  if (m->state == MENU_STATE_MAIN) {
    return false;
  }  
  for (int i = 0; i < m->item_count; ++i) {
    if (m->items[i]->id == id) {
      m->state = m->items[i]->item->execute(m);
    }
  }
}
