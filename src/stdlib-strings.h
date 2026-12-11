#pragma once

#include "stdlib-macros.h"
#include "symbol.h"

ADD_STDLIB_FN_TYPE_DEF(std_str);
ADD_STDLIB_FN_TYPE_DEF(std_str_from_chars);
ADD_STDLIB_FN_TYPE_DEF(std_str_size);
ADD_STDLIB_FN_TYPE_DEF(std_str_len);
ADD_STDLIB_FN_TYPE_DEF(std_str_char);
ADD_STDLIB_FN_TYPE_DEF(std_str_get);
ADD_STDLIB_FN_TYPE_DEF(std_str_set);
ADD_STDLIB_FN_TYPE_DEF(std_str_new);
ADD_STDLIB_FN_TYPE_DEF(std_local_str_new);
ADD_STDLIB_FN_TYPE_DEF(std_str_resize);
ADD_STDLIB_FN_TYPE_DEF(std_str_slice);
ADD_STDLIB_FN_TYPE_DEF(std_str_take);
ADD_STDLIB_FN_TYPE_DEF(std_str_drop);

// Byte validation and read-only string operations shared with the parse-time evaluator.
bool check_str_from_chars_byte(const Datum *argument, char (*fail_msg)[ERR_MSG_SIZE]);

Datum calculate_str_size(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
);

Datum calculate_str_len(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
);

Datum calculate_str_char(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
);

Datum calculate_str_slice(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
);

Datum calculate_str_take(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
);

Datum calculate_str_drop(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
);

#define POPULATE_STDLIB_STRINGS() \
  ADD_FN_SYMBOL("str", std_str); \
  ADD_FN_SYMBOL("str-from-chars", std_str_from_chars); \
  ADD_FN_SYMBOL("str-size", std_str_size); \
  ADD_FN_SYMBOL("str-len", std_str_len); \
  ADD_FN_SYMBOL("str-char", std_str_char); \
  ADD_FN_SYMBOL("str-get", std_str_get); \
  ADD_FN_SYMBOL("str-set", std_str_set); \
  ADD_FN_SYMBOL("str-new", std_str_new); \
  ADD_FN_SYMBOL("local-str-new", std_local_str_new); \
  ADD_FN_SYMBOL("str-resize", std_str_resize); \
  ADD_FN_SYMBOL("str-slice", std_str_slice); \
  ADD_FN_SYMBOL("str-take", std_str_take); \
  ADD_FN_SYMBOL("str-drop", std_str_drop);
