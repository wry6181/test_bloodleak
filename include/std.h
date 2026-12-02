#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

//
// Types - handmade hero style (no C++ classes, just structs and functions)
//

typedef int8_t   i8;
typedef int16_t  i16;
typedef int32_t  i32;
typedef int64_t  i64;
typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef float   f32;
typedef double  f64;
typedef i32     b32;
typedef i8      b8;

//
// Constants
//

#define Byte(n)  ((u64)(n))
#define KByte(n) ((u64)(n) << 10)
#define MByte(n) ((u64)(n) << 20)
#define GByte(n) ((u64)(n) << 30)

#define ArrayCount(a) (sizeof(a)/sizeof((a)[0]))
#define OffsetOf(type, member) __builtin_offsetof(type, member)

//
// Arena Allocator
//

typedef struct {
    u64 capacity;
    u64 pos;
    u8 *base;
} arena;

#define ARENA_ALIGN (sizeof(void *))
#define ARENA_BASE_OFFSET (sizeof(arena))

static arena *arena_create(u64 capacity) {
    u64 total = sizeof(arena) + capacity;
    arena *a = (arena *)malloc(total);
    if (!a) return 0;
    memset(a, 0, sizeof(arena));
    a->capacity = total;
    a->base = (u8 *)a;
    a->pos = ARENA_BASE_OFFSET;
    return a;
}

static void arena_destroy(arena *a) {
    if (a) free(a);
}

static void *arena_push(arena *a, u64 size, b32 zero) {
    u64 pos = a->pos;
    u64 aligned = (pos + (ARENA_ALIGN - 1)) & ~(ARENA_ALIGN - 1);
    u64 new_pos = aligned + size;
    if (new_pos > a->capacity) return 0;
    a->pos = new_pos;
    void *ptr = a->base + aligned;
    if (zero) memset(ptr, 0, size);
    return ptr;
}

static void arena_pop(arena *a, u64 size) {
    if (size > a->pos - ARENA_BASE_OFFSET) size = a->pos - ARENA_BASE_OFFSET;
    a->pos -= size;
}

static void arena_reset(arena *a) {
    a->pos = ARENA_BASE_OFFSET;
}

#define PushStruct(arena, type) (type *)arena_push(arena, sizeof(type), false)
#define PushStructZero(arena, type) (type *)arena_push(arena, sizeof(type), true)
#define PushArray(arena, type, count) (type *)arena_push(arena, sizeof(type)*(count), false)
#define PushArrayZero(arena, type, count) (type *)arena_push(arena, sizeof(type)*(count), true)

//
// String8
//

typedef struct {
    u8 *str;
    u64 size;
} string8;

#define S8(lit) (string8){(u8 *)(lit), sizeof(lit) - 1}
#define S8Null (string8){0, 0}

static b32 s8_equal(string8 a, string8 b) {
    if (a.size != b.size) return false;
    return memcmp(a.str, b.str, a.size) == 0;
}

static string8 s8_substr(string8 str, u64 start, u64 end) {
    if (start > end) end = start;
    if (end > str.size) end = str.size;
    return (string8){str.str + start, end - start};
}

static u64 s8_len(string8 s) { return s.size; }
static u8 *s8_ptr(string8 s) { return s.str; }

//
// Print helpers
//

#define Printf(...) printf(__VA_ARGS__)
#define PrintS8(s) printf("%.*s", (i32)(s).size, (s).str)