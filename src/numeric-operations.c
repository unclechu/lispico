#include <string.h>

#include "numeric-operations.h"

// Explicit allowlist: sharing calculations does not expose arbitrary runtime
// functions to the restricted parser evaluator.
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
  };
  for (size_t i = 0; i < (sizeof(functions) / sizeof(functions[0])); i++) {
    if (strcmp(functions[i].name, name) == 0) return functions[i].function;
  }
  return NULL;
}
