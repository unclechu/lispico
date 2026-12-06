#include "stdlib-boolean.h"
#include "stdlib-validation-utils.h"
#include "symbol-error.h"
#include "wipe-memory.h"

// Read a numeric truth value with the same rules as `(and)` and `(or)`.
// Zero is false and every nonzero u32, i32, or f32 value is true.
static bool read_boolean(
  Interpreter *interpreter,
  const Datum *argument,
  const char *fn_name,
  bool *truth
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

  char fail_msg[ERR_MSG_SIZE] = {'\0'};
  snprintf(
    fail_msg,
    sizeof(fail_msg),
    "(%s) condition must be a numeric value",
    fn_name
  );
  report_evaluation_failure(interpreter, fail_msg);
  wipe_memory(fail_msg, sizeof(fail_msg));
  return false;
}

// (not VALUE) — Return the normalized logical inverse as u32 0 or 1.
Datum std_not(Interpreter *interpreter, const Datum *args, size_t argc) {
  Datum result = { .kind = SYM_EMPTY };
  char fail_msg[ERR_MSG_SIZE] = {'\0'};
  const char fn_name[] = "not";

  if (!validate_argc(interpreter, fn_name, &fail_msg, 1, argc)) return result;

  bool truth = false;
  if (!read_boolean(interpreter, &args[0], fn_name, &truth)) return result;

  return (Datum) {
    .kind = SYM_VARIABLE,
    .as.value = { .type = TYPE_U32, .as.u32 = truth ? 0u : 1u },
  };
}

// `(xor VALUE…)` — Return 1 _iff_ an odd number of arguments are truthy.
// Every argument is evaluated by the ordinary native-call machinery.
Datum std_xor(Interpreter *interpreter, const Datum *args, size_t argc) {
  Datum result = { .kind = SYM_EMPTY };
  const char fn_name[] = "xor";
  bool parity = false;

  for (size_t i = 0; i < argc; ++i) {
    bool truth = false;
    if (!read_boolean(interpreter, &args[i], fn_name, &truth)) return result;
    if (truth) parity = !parity;
  }

  return (Datum) {
    .kind = SYM_VARIABLE,
    .as.value = { .type = TYPE_U32, .as.u32 = parity ? 1u : 0u },
  };
}
