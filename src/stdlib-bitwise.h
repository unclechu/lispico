#pragma once

#include "stdlib-macros.h"
#include "symbol.h"

ADD_STDLIB_FN_TYPE_DEF(std_bit_and);
ADD_STDLIB_FN_TYPE_DEF(std_bit_or);
ADD_STDLIB_FN_TYPE_DEF(std_bit_xor);
ADD_STDLIB_FN_TYPE_DEF(std_bit_not);
ADD_STDLIB_FN_TYPE_DEF(std_bit_shl);
ADD_STDLIB_FN_TYPE_DEF(std_bit_shr);
ADD_STDLIB_FN_TYPE_DEF(std_bit_sar);
ADD_STDLIB_FN_TYPE_DEF(std_bit_rol);
ADD_STDLIB_FN_TYPE_DEF(std_bit_ror);
ADD_STDLIB_FN_TYPE_DEF(std_bit_cast);
ADD_STDLIB_FN_TYPE_DEF(std_host_endianness);

#define POPULATE_STDLIB_BITWISE() \
  ADD_FN_SYMBOL("bit-and", std_bit_and); \
  ADD_FN_SYMBOL("bit-or", std_bit_or); \
  ADD_FN_SYMBOL("bit-xor", std_bit_xor); \
  ADD_FN_SYMBOL("bit-not", std_bit_not); \
  ADD_FN_SYMBOL("bit-shl", std_bit_shl); \
  ADD_FN_SYMBOL("bit-shr", std_bit_shr); \
  ADD_FN_SYMBOL("bit-sar", std_bit_sar); \
  ADD_FN_SYMBOL("bit-rol", std_bit_rol); \
  ADD_FN_SYMBOL("bit-ror", std_bit_ror); \
  ADD_FN_SYMBOL("bit-cast", std_bit_cast); \
  ADD_FN_SYMBOL("host-endianness", std_host_endianness);
