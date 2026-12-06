#pragma once

#include "stdlib-macros.h"
#include "symbol.h"

ADD_STDLIB_FN_TYPE_DEF(std_depth);
ADD_STDLIB_FN_TYPE_DEF(std_call_depth);
ADD_STDLIB_FN_TYPE_DEF(std_fn_depth);
ADD_STDLIB_FN_TYPE_DEF(std_fn_return_depth);
ADD_STDLIB_FN_TYPE_DEF(std_get_arg);
ADD_STDLIB_FN_TYPE_DEF(std_discard);
ADD_STDLIB_FN_TYPE_DEF(std_last_val);
ADD_STDLIB_FN_TYPE_DEF(std_get_context);
ADD_STDLIB_FN_TYPE_DEF(std_loop_break_depth);
ADD_STDLIB_FN_TYPE_DEF(std_break);

#define POPULATE_STDLIB_SEQUENCES() \
  ADD_FN_SYMBOL("discard", std_discard); \
  ADD_FN_SYMBOL("last-val", std_last_val); \
  ADD_FN_SYMBOL("get-context", std_get_context); \
  ADD_FN_SYMBOL("depth", std_depth); \
  ADD_FN_SYMBOL("call-depth", std_call_depth); \
  ADD_FN_SYMBOL("fn-depth", std_fn_depth); \
  ADD_FN_SYMBOL("fn-return-depth", std_fn_return_depth); \
  ADD_FN_SYMBOL("get-arg", std_get_arg); \
  ADD_FN_SYMBOL("loop-break-depth", std_loop_break_depth); \
  ADD_FN_SYMBOL("break", std_break);
