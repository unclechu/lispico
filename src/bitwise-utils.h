#pragma once

#include <stdio.h>
#include <string.h>

#include "numeric-operations.h"

// Read and write object representations without signed shifts or aliasing.
static inline bool bitwise_integer(const Datum *arg) {
  return (
    arg->kind == SYM_VARIABLE &&
    (arg->as.value.type == TYPE_U32 || arg->as.value.type == TYPE_I32)
  );
}

static inline uint32_t bitwise_bits(const Value *value) {
  uint32_t bits = 0;
  switch (value->type) {
    case TYPE_U32: return value->as.u32;
    case TYPE_I32: memcpy(&bits, &value->as.i32, sizeof(bits)); break;
    case TYPE_F32: memcpy(&bits, &value->as.f32, sizeof(bits)); break;
    default: break;
  }
  return bits;
}

static inline Datum bitwise_result(ValueType type, uint32_t bits) {
  Datum result = { .kind = SYM_VARIABLE, .as.value.type = type };
  switch (type) {
    case TYPE_U32: result.as.value.as.u32 = bits; break;
    case TYPE_I32: memcpy(&result.as.value.as.i32, &bits, sizeof(bits)); break;
    case TYPE_F32: memcpy(&result.as.value.as.f32, &bits, sizeof(bits)); break;
    default: return (Datum) {0};
  }
  return result;
}

static inline Datum bitwise_failure(
  char (*fail_msg)[ERR_MSG_SIZE],
  const char *name,
  const char *message
) {
  snprintf(*fail_msg, ERR_MSG_SIZE, "(%s) %s", name, message);
  return (Datum) {0};
}

// A count or index is always an unsigned integer in the 32-bit word’s range.
static inline bool bitwise_valid_count(const Datum *arg) {
  return (
    arg->kind == SYM_VARIABLE &&
    arg->as.value.type == TYPE_U32 &&
    arg->as.value.as.u32 < 32u
  );
}
