#pragma once

#include "stdlib-macros.h"
#include "symbol.h"

ADD_STDLIB_FN_TYPE_DEF(std_not);
ADD_STDLIB_FN_TYPE_DEF(std_xor);

#define POPULATE_STDLIB_BOOLEAN() \
  ADD_FN_SYMBOL("not", std_not); \
  ADD_FN_SYMBOL("xor", std_xor);
