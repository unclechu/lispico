#pragma once

#include "storage.h"
#include "wipe-memory.h"

// Calculations accept evaluated arguments, write a diagnostic on failure and
// return SYM_EMPTY. They never access an interpreter or report an error.
typedef Datum (*NumericFunction)(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
);

#define DECLARE_NUMERIC_FUNCTION(name) \
  Datum calculate_##name(const Datum *args, size_t argc, char (*fail_msg)[ERR_MSG_SIZE])

DECLARE_NUMERIC_FUNCTION(add);
DECLARE_NUMERIC_FUNCTION(subtract);
DECLARE_NUMERIC_FUNCTION(mul);
DECLARE_NUMERIC_FUNCTION(divide);
DECLARE_NUMERIC_FUNCTION(div);
DECLARE_NUMERIC_FUNCTION(mod);
DECLARE_NUMERIC_FUNCTION(floor);
DECLARE_NUMERIC_FUNCTION(ceiling);
DECLARE_NUMERIC_FUNCTION(round);
DECLARE_NUMERIC_FUNCTION(trunc);
DECLARE_NUMERIC_FUNCTION(abs);
DECLARE_NUMERIC_FUNCTION(min);
DECLARE_NUMERIC_FUNCTION(max);
DECLARE_NUMERIC_FUNCTION(clamp);
DECLARE_NUMERIC_FUNCTION(pow);
DECLARE_NUMERIC_FUNCTION(sqrt);
DECLARE_NUMERIC_FUNCTION(log);
DECLARE_NUMERIC_FUNCTION(log10);
DECLARE_NUMERIC_FUNCTION(exp);
DECLARE_NUMERIC_FUNCTION(sin);
DECLARE_NUMERIC_FUNCTION(cos);
DECLARE_NUMERIC_FUNCTION(tan);
DECLARE_NUMERIC_FUNCTION(asin);
DECLARE_NUMERIC_FUNCTION(acos);
DECLARE_NUMERIC_FUNCTION(atan);
DECLARE_NUMERIC_FUNCTION(atan2);
DECLARE_NUMERIC_FUNCTION(hypot);
DECLARE_NUMERIC_FUNCTION(not);
DECLARE_NUMERIC_FUNCTION(xor);

DECLARE_NUMERIC_FUNCTION(bit_and);
DECLARE_NUMERIC_FUNCTION(bit_or);
DECLARE_NUMERIC_FUNCTION(bit_xor);
DECLARE_NUMERIC_FUNCTION(bit_not);
DECLARE_NUMERIC_FUNCTION(bit_shl);
DECLARE_NUMERIC_FUNCTION(bit_shr);
DECLARE_NUMERIC_FUNCTION(bit_sar);
DECLARE_NUMERIC_FUNCTION(bit_rol);
DECLARE_NUMERIC_FUNCTION(bit_ror);
DECLARE_NUMERIC_FUNCTION(bit_cast);
DECLARE_NUMERIC_FUNCTION(host_endianness);

DECLARE_NUMERIC_FUNCTION(bit_count);
DECLARE_NUMERIC_FUNCTION(bit_clz);
DECLARE_NUMERIC_FUNCTION(bit_ctz);
DECLARE_NUMERIC_FUNCTION(bit_test);
DECLARE_NUMERIC_FUNCTION(bit_set);
DECLARE_NUMERIC_FUNCTION(bit_clear);
DECLARE_NUMERIC_FUNCTION(bit_toggle);
DECLARE_NUMERIC_FUNCTION(bit_reverse);
DECLARE_NUMERIC_FUNCTION(bit_bswap);

#undef DECLARE_NUMERIC_FUNCTION

NumericFunction find_numeric_function(const char *name);

// Only the runtime adapter writes evaluation state. The parser reports the
// same diagnostic through its own source-located error reporting instead.
#define DEFINE_NUMERIC_RUNTIME_WRAPPER(name) \
  Datum std_##name(Interpreter *interpreter, const Datum *args, size_t argc) { \
    char fail_msg[ERR_MSG_SIZE] = {'\0'}; \
    Datum result = calculate_##name(args, argc, &fail_msg); \
    if (result.kind == SYM_EMPTY) report_evaluation_failure(interpreter, fail_msg); \
    memory_shred(&interpreter->memory, fail_msg, sizeof(fail_msg)); \
    return result; \
  }
