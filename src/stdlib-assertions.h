#pragma once

#include "stdlib-macros.h"
#include "symbol.h"

ADD_STDLIB_FN_TYPE_DEF(std_assert);
ADD_STDLIB_FN_TYPE_DEF(std_fail);
ADD_STDLIB_FN_TYPE_DEF(std_fail_poly);

#define POPULATE_STDLIB_ASSERTIONS() \
  ADD_FN_SYMBOL("assert", std_assert); \
  ADD_FN_SYMBOL("fail", std_fail); \
  ADD_FN_SYMBOL("fail-poly", std_fail_poly);
