#include <string.h>

#include "numeric-operations.h"

// Explicit allowlist: sharing calculations does not expose arbitrary runtime
// functions to the parse-time evaluator.
NumericFunction find_numeric_function(const char *name) {
  static const struct {
    const char *name;
    NumericFunction function;
  } functions[] = {
    { "+", calculate_add },
    { "-", calculate_subtract },
    { "*", calculate_mul },
    { "/", calculate_divide },
    { "div", calculate_div },
    { "mod", calculate_mod },
    { "floor", calculate_floor },
    { "ceiling", calculate_ceiling },
    { "round", calculate_round },
    { "trunc", calculate_trunc },
    { "abs", calculate_abs },
    { "min", calculate_min },
    { "max", calculate_max },
    { "clamp", calculate_clamp },
    { "pow", calculate_pow },
    { "sqrt", calculate_sqrt },
    { "log", calculate_log },
    { "log10", calculate_log10 },
    { "exp", calculate_exp },
    { "sin", calculate_sin },
    { "cos", calculate_cos },
    { "tan", calculate_tan },
    { "asin", calculate_asin },
    { "acos", calculate_acos },
    { "atan", calculate_atan },
    { "atan2", calculate_atan2 },
    { "hypot", calculate_hypot },
    { "not", calculate_not },
    { "xor", calculate_xor },
    { "bit-and", calculate_bit_and },
    { "bit-or", calculate_bit_or },
    { "bit-xor", calculate_bit_xor },
    { "bit-not", calculate_bit_not },
    { "bit-shl", calculate_bit_shl },
    { "bit-shr", calculate_bit_shr },
    { "bit-sar", calculate_bit_sar },
    { "bit-rol", calculate_bit_rol },
    { "bit-ror", calculate_bit_ror },
    { "bit-cast", calculate_bit_cast },
    { "host-endianness", calculate_host_endianness },
#ifndef LISPICO_NO_BITWISE_EXTRAS
    { "bit-count", calculate_bit_count },
    { "bit-clz", calculate_bit_clz },
    { "bit-ctz", calculate_bit_ctz },
    { "bit-test", calculate_bit_test },
    { "bit-set", calculate_bit_set },
    { "bit-clear", calculate_bit_clear },
    { "bit-toggle", calculate_bit_toggle },
    { "bit-reverse", calculate_bit_reverse },
    { "bit-bswap", calculate_bit_bswap },
#endif
  };
  for (size_t i = 0; i < (sizeof(functions) / sizeof(functions[0])); i++) {
    if (strcmp(functions[i].name, name) == 0) return functions[i].function;
  }
  return NULL;
}
