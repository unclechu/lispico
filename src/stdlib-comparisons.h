#pragma once

#include "stdlib-macros.h"
#include "symbol.h"

// Shared scalar comparison semantics, independent of interpreter state.
typedef enum {
  SCALAR_COMPARISON_NONE,
  SCALAR_COMPARISON_EQUAL,
  SCALAR_COMPARISON_NOT_EQUAL,
  SCALAR_COMPARISON_LESS,
  SCALAR_COMPARISON_LESS_EQUAL,
  SCALAR_COMPARISON_GREATER,
  SCALAR_COMPARISON_GREATER_EQUAL,
} ScalarComparison;

// False means the operation or operand types are unsupported, not that the
// comparison itself is false. A valid comparison writes its result to `truth`.
bool compare_scalar_values(Value a, Value b, ScalarComparison operation, bool *truth);

ADD_STDLIB_FN_TYPE_DEF(std_less);
ADD_STDLIB_FN_TYPE_DEF(std_less_equal);
ADD_STDLIB_FN_TYPE_DEF(std_greater);
ADD_STDLIB_FN_TYPE_DEF(std_greater_equal);
ADD_STDLIB_FN_TYPE_DEF(std_equal);
ADD_STDLIB_FN_TYPE_DEF(std_not_equal);

#define POPULATE_STDLIB_COMPARISONS() \
  ADD_FN_SYMBOL("<", std_less); \
  ADD_FN_SYMBOL("<=", std_less_equal); \
  ADD_FN_SYMBOL(">", std_greater); \
  ADD_FN_SYMBOL(">=", std_greater_equal); \
  ADD_FN_SYMBOL("==", std_equal); \
  ADD_FN_SYMBOL("!=", std_not_equal);
