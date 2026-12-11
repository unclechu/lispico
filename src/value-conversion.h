#pragma once

#include "memory-operations.h"

#include "symbol.h"

// Canonical numeric spelling, shared with runtime (type s …).
// See `stdlib-types.c` for the implementation.
int format_scalar_number(char *text, size_t capacity, Value source);

// No interpreter state or allocation. A string result borrows source or `text`.
// See `stdlib-types.c` for the implementation.
bool convert_scalar_value(
  Value source,
  ValueType target_type,
  char (*text)[NUMBER_TEXT_CAPACITY],
  Value *result,
  const char *fn_name,
  char (*fail_msg)[ERR_MSG_SIZE]
);

bool convert_scalar_value_with_memory(
  const MemoryState *memory,
  Value source,
  ValueType target_type,
  char (*text)[NUMBER_TEXT_CAPACITY],
  Value *result,
  const char *fn_name,
  char (*fail_msg)[ERR_MSG_SIZE]
);
