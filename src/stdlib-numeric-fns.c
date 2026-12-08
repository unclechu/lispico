#include <math.h>

#include "stdlib-numeric-fns.h"
#include "stdlib-validation-utils.h"
#include "numeric-operations.h"

// (abs) — Absolute value of a numeric value
Datum calculate_abs(const Datum *args, size_t argc, char (*fail_msg)[ERR_MSG_SIZE]) {
  Datum return_value = { .kind = SYM_EMPTY };
  const char fn_name[] = "abs";

  if (!check_unary_numeric_input(fn_name, fail_msg, args, argc))
    return return_value;

  Value value = args[0].as.value;

  switch (value.type) {
    case TYPE_U32: break; // For u32 the operation always returns the same value

    case TYPE_I32:
      if (value.as.i32 == INT32_MIN) {
        snprintf(*fail_msg, sizeof(*fail_msg), "(%s) result exceeds i32 range", fn_name);
        goto fail;
      }
      if (value.as.i32 < 0) value.as.i32 = -value.as.i32;
      break;

    case TYPE_F32:
      if (!isfinite(value.as.f32)) goto invalid_value;
      value.as.f32 = fabsf(value.as.f32);
      break;

    default:
      describe_unexpected_value_type(fn_name, fail_msg, value.type);
      return return_value;
  }

  return_value = (Datum) { .kind = SYM_VARIABLE, .as.value = value };
  return return_value;

  invalid_value:
    snprintf(*fail_msg, sizeof(*fail_msg), "(%s) expects a finite numeric value", fn_name);
    goto fail;

  fail:
    return return_value;
}

// Select the minimum or maximum of one or more numeric values.
static Datum calculate_minmax_generic(
  char (*fail_msg)[ERR_MSG_SIZE],
  const Datum *args,
  size_t argc,
  const char *fn_name,
  bool is_min
) {
  Datum return_value = { .kind = SYM_EMPTY };

  if (argc == 0) {
    snprintf(*fail_msg, sizeof(*fail_msg), "(%s) expects at least 1 argument", fn_name);
    goto fail;
  }

  if (args[0].kind != SYM_VARIABLE) goto invalid_value;

  Value selected = args[0].as.value;

  switch (selected.type) {
    case TYPE_U32:
    case TYPE_I32:
      break;

    case TYPE_F32:
      if (!isfinite(selected.as.f32)) goto invalid_value;
      break;

    default: goto invalid_value;
  }

  // Compare all remaining arguments against the selected value.
  for (size_t i = 1; i < argc; i++) {
    if (args[i].kind != SYM_VARIABLE) goto invalid_value;

    Value current = args[i].as.value;

    if (current.type != selected.type) {
      snprintf(
        *fail_msg,
        sizeof(*fail_msg),
        "(%s) expects all arguments to be of the same type",
        fn_name
      );
      goto fail;
    }

    bool replace = false;

    switch (selected.type) {
      case TYPE_U32:
        replace = is_min ? current.as.u32 < selected.as.u32 : current.as.u32 > selected.as.u32;
        break;

      case TYPE_I32:
        replace = is_min ? current.as.i32 < selected.as.i32 : current.as.i32 > selected.as.i32;
        break;

      case TYPE_F32:
        if (!isfinite(current.as.f32)) goto invalid_value;
        replace = is_min ? current.as.f32 < selected.as.f32 : current.as.f32 > selected.as.f32;
        break;

      default: goto invalid_value;
    }

    if (replace) selected = current;
  }

  return_value = (Datum) { .kind = SYM_VARIABLE, .as.value = selected };
  return return_value;

  invalid_value:
    snprintf(
      *fail_msg,
      sizeof(*fail_msg),
      "(%s) expects finite numeric values (u32, i32, or f32)",
      fn_name
    );
    goto fail;

  fail:
    return return_value;
}

// (min) — Return the smallest of one or more values
Datum calculate_min(const Datum *args, size_t argc, char (*fail_msg)[ERR_MSG_SIZE]) {
  return calculate_minmax_generic(fail_msg, args, argc, "min", true);
}

// (max) — Return the largest of one or more values
Datum calculate_max(const Datum *args, size_t argc, char (*fail_msg)[ERR_MSG_SIZE]) {
  return calculate_minmax_generic(fail_msg, args, argc, "max", false);
}

// (clamp VALUE MIN MAX) — Restrict a numeric value to an inclusive range
Datum calculate_clamp(const Datum *args, size_t argc, char (*fail_msg)[ERR_MSG_SIZE]) {
  Datum return_value = { .kind = SYM_EMPTY };
  const char fn_name[] = "clamp";

  if (!check_argc(fn_name, fail_msg, 3, argc)) return return_value;

  if (
    args[0].kind != SYM_VARIABLE ||
    args[1].kind != SYM_VARIABLE ||
    args[2].kind != SYM_VARIABLE
  ) {
    snprintf(*fail_msg, sizeof(*fail_msg), "(%s) expects three numeric values", fn_name);
    goto fail;
  }

  ValueType type = args[0].as.value.type;

  if (type != args[1].as.value.type || type != args[2].as.value.type) {
    snprintf(*fail_msg, sizeof(*fail_msg), "(%s) expects all arguments of the same type", fn_name);
    goto fail;
  }

  Value value = { .type = type };

  switch (type) {
    case TYPE_U32: {
      uint32_t x = args[0].as.value.as.u32;
      uint32_t min = args[1].as.value.as.u32;
      uint32_t max = args[2].as.value.as.u32;

      if (min > max) goto invalid_range;
      value.as.u32 = x < min ? min : x > max ? max : x;
      break;
    }

    case TYPE_I32: {
      int32_t x = args[0].as.value.as.i32;
      int32_t min = args[1].as.value.as.i32;
      int32_t max = args[2].as.value.as.i32;

      if (min > max) goto invalid_range;
      value.as.i32 = x < min ? min : x > max ? max : x;
      break;
    }

    case TYPE_F32: {
      float x = args[0].as.value.as.f32;
      float min = args[1].as.value.as.f32;
      float max = args[2].as.value.as.f32;

      if (!isfinite(x) || !isfinite(min) || !isfinite(max)) goto invalid_value;
      if (min > max) goto invalid_range;

      value.as.f32 = x < min ? min : x > max ? max : x;
      break;
    }

    default:
      describe_unexpected_value_type(fn_name, fail_msg, type);
      return return_value;
  }

  return_value = (Datum) { .kind = SYM_VARIABLE, .as.value = value };
  return return_value;

  invalid_value:
    snprintf(*fail_msg, sizeof(*fail_msg), "(%s) expects finite numeric values", fn_name);
    goto fail;

  invalid_range:
    snprintf(*fail_msg, sizeof(*fail_msg), "(%s) minimum exceeds maximum", fn_name);
    goto fail;

  fail:
    return return_value;
}

// Runtime adapters report the shared diagnostic in the evaluation context.
DEFINE_NUMERIC_RUNTIME_WRAPPER(abs)
DEFINE_NUMERIC_RUNTIME_WRAPPER(min)
DEFINE_NUMERIC_RUNTIME_WRAPPER(max)
DEFINE_NUMERIC_RUNTIME_WRAPPER(clamp)
