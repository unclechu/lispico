#include "stdlib-boolean.h"
#include "stdlib-validation-utils.h"
#include "symbol-error.h"
#include "numeric-operations.h"

// Read a numeric truth value with the same rules as `(and)` and `(or)`.
// Zero is false and every nonzero u32, i32, or f32 value is true.
static bool read_boolean(
  const Datum *argument,
  const char *fn_name,
  bool *truth,
  char (*fail_msg)[ERR_MSG_SIZE]
) {
  if (argument->kind == SYM_VARIABLE) {
    switch (argument->as.value.type) {
      case TYPE_U32:
        *truth = argument->as.value.as.u32 != 0;
        return true;
      case TYPE_I32:
        *truth = argument->as.value.as.i32 != 0;
        return true;
      case TYPE_F32:
        *truth = argument->as.value.as.f32 != 0.0f;
        return true;
      default:
        break;
    }
  }

  snprintf(
    *fail_msg,
    sizeof(*fail_msg),
    "(%s) condition must be a numeric value",
    fn_name
  );
  return false;
}

// (not VALUE) — Return the normalized logical inverse as u32 0 or 1.
Datum calculate_not(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
) {
  Datum result = { .kind = SYM_EMPTY };
  const char fn_name[] = "not";

  if (!check_argc(fn_name, fail_msg, 1, argc)) return result;

  bool truth = false;
  if (!read_boolean(&args[0], fn_name, &truth, fail_msg)) return result;

  return (Datum) {
    .kind = SYM_VARIABLE,
    .as.value = { .type = TYPE_U32, .as.u32 = truth ? 0u : 1u },
  };
}

// `(xor VALUE…)` — Return 1 _iff_ an odd number of arguments are truthy.
// Both callers resolve all arguments before invoking this calculation.
Datum calculate_xor(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
) {
  Datum result = { .kind = SYM_EMPTY };
  const char fn_name[] = "xor";
  bool parity = false;

  for (size_t i = 0; i < argc; ++i) {
    bool truth = false;
    if (!read_boolean(&args[i], fn_name, &truth, fail_msg)) return result;
    if (truth) parity = !parity;
  }

  return (Datum) {
    .kind = SYM_VARIABLE,
    .as.value = { .type = TYPE_U32, .as.u32 = parity ? 1u : 0u },
  };
}

// Only the runtime adapters report failures to the interpreter.
DEFINE_NUMERIC_RUNTIME_WRAPPER(not)
DEFINE_NUMERIC_RUNTIME_WRAPPER(xor)
