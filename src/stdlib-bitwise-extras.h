#pragma once

#include "stdlib-macros.h"
#include "symbol.h"

ADD_STDLIB_FN_TYPE_DEF(std_bit_count);
ADD_STDLIB_FN_TYPE_DEF(std_bit_clz);
ADD_STDLIB_FN_TYPE_DEF(std_bit_ctz);
ADD_STDLIB_FN_TYPE_DEF(std_bit_test);
ADD_STDLIB_FN_TYPE_DEF(std_bit_set);
ADD_STDLIB_FN_TYPE_DEF(std_bit_clear);
ADD_STDLIB_FN_TYPE_DEF(std_bit_toggle);
ADD_STDLIB_FN_TYPE_DEF(std_bit_reverse);
ADD_STDLIB_FN_TYPE_DEF(std_bit_bswap);

#define POPULATE_STDLIB_BITWISE_EXTRAS() \
  ADD_FN_SYMBOL("bit-count", std_bit_count); \
  ADD_FN_SYMBOL("bit-clz", std_bit_clz); \
  ADD_FN_SYMBOL("bit-ctz", std_bit_ctz); \
  ADD_FN_SYMBOL("bit-test", std_bit_test); \
  ADD_FN_SYMBOL("bit-set", std_bit_set); \
  ADD_FN_SYMBOL("bit-clear", std_bit_clear); \
  ADD_FN_SYMBOL("bit-toggle", std_bit_toggle); \
  ADD_FN_SYMBOL("bit-reverse", std_bit_reverse); \
  ADD_FN_SYMBOL("bit-bswap", std_bit_bswap);
