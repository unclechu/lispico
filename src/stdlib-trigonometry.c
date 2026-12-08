#include <math.h>

#include "stdlib-trigonometry.h"
#include "stdlib-validation-utils.h"
#include "numeric-operations.h"

// Apply a unary f32 trigonometric function.
static Datum calculate_unary_trigonometry(
  char (*fail_msg)[ERR_MSG_SIZE],
  const Datum *args,
  size_t argc,
  const char *fn_name,
  float (*operation)(float),
  bool unit_interval_only
) {
  Datum return_value = { .kind = SYM_EMPTY };

  if (!check_unary_numeric_input(fn_name, fail_msg, args, argc))
    return return_value;

  if (args[0].as.value.type != TYPE_F32) {
    snprintf(*fail_msg, sizeof(*fail_msg), "(%s) expects an f32 value", fn_name);
    goto fail;
  }

  float input = args[0].as.value.as.f32;

  if (!isfinite(input)) goto invalid_value;

  // (asin) and (acos) are defined for real inputs only within [-1, 1].
  if (unit_interval_only && (input < -1.0f || input > 1.0f))
    goto invalid_value;

  float result = operation(input);

  if (!isfinite(result)) goto invalid_value;

  return_value = (Datum) {
    .kind = SYM_VARIABLE,
    .as.value = { .type = TYPE_F32, .as.f32 = result },
  };

  return return_value;

  invalid_value:
    snprintf(
      *fail_msg,
      sizeof(*fail_msg),
      "(%s) input is outside the finite mathematical domain",
      fn_name
    );
    goto fail;

  fail:
    return return_value;
}

// Apply a binary f32 trigonometric or geometric function.
static Datum calculate_binary_trigonometry(
  char (*fail_msg)[ERR_MSG_SIZE],
  const Datum *args,
  size_t argc,
  const char *fn_name,
  float (*operation)(float, float)
) {
  Datum return_value = { .kind = SYM_EMPTY };

  if (!check_two_same_type_variables_inputs(fn_name, fail_msg, args, argc))
    return return_value;

  if (args[0].as.value.type != TYPE_F32) {
    snprintf(*fail_msg, sizeof(*fail_msg), "(%s) expects f32 arguments", fn_name);
    goto fail;
  }

  float a = args[0].as.value.as.f32;
  float b = args[1].as.value.as.f32;

  if (!isfinite(a) || !isfinite(b)) goto invalid_value;

  float result = operation(a, b);

  if (!isfinite(result)) goto invalid_value;

  return_value = (Datum) {
    .kind = SYM_VARIABLE,
    .as.value = { .type = TYPE_F32, .as.f32 = result },
  };

  return return_value;

  invalid_value:
    snprintf(
      *fail_msg,
      sizeof(*fail_msg),
      "(%s) invalid floating-point input or result",
      fn_name
    );
    goto fail;

  fail:
    return return_value;
}

// (sin) — Sine of an angle in radians
Datum calculate_sin(const Datum *args, size_t argc, char (*fail_msg)[ERR_MSG_SIZE]) {
  return calculate_unary_trigonometry(fail_msg, args, argc, "sin", sinf, false);
}

// (cos) — Cosine of an angle in radians
Datum calculate_cos(const Datum *args, size_t argc, char (*fail_msg)[ERR_MSG_SIZE]) {
  return calculate_unary_trigonometry(fail_msg, args, argc, "cos", cosf, false);
}

// (tan) — Tangent of an angle in radians
Datum calculate_tan(const Datum *args, size_t argc, char (*fail_msg)[ERR_MSG_SIZE]) {
  return calculate_unary_trigonometry(fail_msg, args, argc, "tan", tanf, false);
}

// (asin) — Inverse sine, returning radians
Datum calculate_asin(const Datum *args, size_t argc, char (*fail_msg)[ERR_MSG_SIZE]) {
  return calculate_unary_trigonometry(fail_msg, args, argc, "asin", asinf, true);
}

// (acos) — Inverse cosine, returning radians
Datum calculate_acos(const Datum *args, size_t argc, char (*fail_msg)[ERR_MSG_SIZE]) {
  return calculate_unary_trigonometry(fail_msg, args, argc, "acos", acosf, true);
}

// (atan) — Inverse tangent, returning radians
Datum calculate_atan(const Datum *args, size_t argc, char (*fail_msg)[ERR_MSG_SIZE]) {
  return calculate_unary_trigonometry(fail_msg, args, argc, "atan", atanf, false);
}

// (atan2 Y X) — Angle of a vector, returning radians
Datum calculate_atan2(const Datum *args, size_t argc, char (*fail_msg)[ERR_MSG_SIZE]) {
  return calculate_binary_trigonometry(fail_msg, args, argc, "atan2", atan2f);
}

// (hypot X Y) — Euclidean distance, sqrt(X*X + Y*Y)
Datum calculate_hypot(const Datum *args, size_t argc, char (*fail_msg)[ERR_MSG_SIZE]) {
  return calculate_binary_trigonometry(fail_msg, args, argc, "hypot", hypotf);
}

// Runtime adapters report the shared diagnostic in the evaluation context.
DEFINE_NUMERIC_RUNTIME_WRAPPER(sin)
DEFINE_NUMERIC_RUNTIME_WRAPPER(cos)
DEFINE_NUMERIC_RUNTIME_WRAPPER(tan)
DEFINE_NUMERIC_RUNTIME_WRAPPER(asin)
DEFINE_NUMERIC_RUNTIME_WRAPPER(acos)
DEFINE_NUMERIC_RUNTIME_WRAPPER(atan)
DEFINE_NUMERIC_RUNTIME_WRAPPER(atan2)
DEFINE_NUMERIC_RUNTIME_WRAPPER(hypot)
