#include <inttypes.h>
#include <float.h>
#include <string.h>

#include "stdlib-types.h"
#include "value-conversion.h"
#include "stdlib-variables.h"
#include "stdlib-validation-utils.h"
#include "symbol-error.h"
#include "symbol-print.h"
#include "number.h"
#include "wipe-memory.h"
#include "evaluate.h"

// Format a numeric scalar using the canonical spelling of runtime (type s …).
int format_scalar_number(char *text, size_t capacity, Value source) {
  switch (source.type) {
    case TYPE_U32: return snprintf(text, capacity, "%" PRIu32, source.as.u32);
    case TYPE_I32: return snprintf(text, capacity, "%" PRId32, source.as.i32);
    case TYPE_F32: return snprintf(text, capacity, "%.*g", FLT_DECIMAL_DIG, source.as.f32);
    default: return -1;
  }
}

// Pure scalar conversion shared by runtime (type) and parse-time (type).
// A converted string borrows either the source string or the caller’s buffer.
bool convert_scalar_value_with_memory(
  const MemoryState *memory,
  Value source,
  ValueType target_type,
  char (*text)[NUMBER_TEXT_CAPACITY],
  Value *result,
  const char *fn_name,
  char (*fail_msg)[ERR_MSG_SIZE]
) {
  Value converted = { .type = target_type };

  // String to number conversion
  if (source.type == TYPE_STRING && target_type != TYPE_STRING) {
    NumberParseResult status = parse_number_text_with_memory(
      memory,
      source.as.string,
      target_type,
      &converted
    );

    switch (status) {
      case NUMBER_PARSE_OK: goto success;

      case NUMBER_PARSE_INVALID:
        snprintf(
          *fail_msg,
          sizeof(*fail_msg),
          "(%s) invalid numeric string for %s",
          fn_name,
          show_ValueType(target_type)
        );
        goto fail;

      case NUMBER_PARSE_INVALID_EXPONENT:
        snprintf(*fail_msg, sizeof(*fail_msg), "(%s) invalid numeric exponent", fn_name);
        goto fail;

      case NUMBER_PARSE_OUT_OF_RANGE:
        goto out_of_range;

      case NUMBER_PARSE_TOO_LONG:
        snprintf(*fail_msg, sizeof(*fail_msg), "(%s) numeric string is too long", fn_name);
        goto fail;

      default:
        snprintf(*fail_msg, sizeof(*fail_msg), "(%s) unknown numeric parsing error", fn_name);
        goto fail;
    }
  }

  // Number to string, or string identity conversion
  if (target_type == TYPE_STRING) {
    // Nothing to do, it’s already a string
    if (source.type == TYPE_STRING) {
      converted = source;
      goto success;
    }

    if (source.type != TYPE_U32 && source.type != TYPE_I32 && source.type != TYPE_F32)
      goto unsupported;
    int length = format_scalar_number(*text, sizeof(*text), source);

    if (length < 0 || (size_t)length >= sizeof(*text)) {
      snprintf(*fail_msg, sizeof(*fail_msg), "(%s) unable to format number", fn_name);
      goto fail;
    }

    // Borrow the caller’s formatting buffer; the caller owns any final copy.
    converted.as.string = (String) {
      .data = *text,
      .length = (size_t)length,
      .base = *text,
      .nul_terminated = true,
    };
    goto success;
  }

  // Numeric-to-numeric conversions
  switch (source.type) {
    case TYPE_U32:
      switch (target_type) {
        case TYPE_U32: converted.as.u32 = source.as.u32; break;
        case TYPE_I32:
          if (source.as.u32 > INT32_MAX) goto out_of_range;
          converted.as.i32 = (int32_t)source.as.u32;
          break;
        case TYPE_F32: converted.as.f32 = (float)source.as.u32; break;
        default: goto unsupported;
      }
      break;

    case TYPE_I32:
      switch (target_type) {
        case TYPE_U32:
          if (source.as.i32 < 0) goto out_of_range;
          converted.as.u32 = (uint32_t)source.as.i32;
          break;
        case TYPE_I32: converted.as.i32 = source.as.i32; break;
        case TYPE_F32: converted.as.f32 = (float)source.as.i32; break;
        default: goto unsupported;
      }
      break;

    case TYPE_F32:
      switch (target_type) {
        case TYPE_U32:
          if (!(source.as.f32 >= 0.0f && source.as.f32 < 4294967296.0f))
            goto out_of_range;
          converted.as.u32 = (uint32_t)source.as.f32;
          break;
        case TYPE_I32:
          if (!(source.as.f32 >= -2147483648.0f && source.as.f32 < 2147483648.0f))
            goto out_of_range;
          converted.as.i32 = (int32_t)source.as.f32;
          break;
        case TYPE_F32: converted.as.f32 = source.as.f32; break;
        default: goto unsupported;
      }
      break;

    default: goto unsupported;
  }

  goto success;

  success:
    *result = converted;
    return true;

  out_of_range:
    snprintf(
      *fail_msg,
      sizeof(*fail_msg),
      "(%s) value is out of range for %s",
      fn_name,
      show_ValueType(target_type)
    );
    goto fail;

  unsupported:
    snprintf(
      *fail_msg,
      sizeof(*fail_msg),
      "(%s) unsupported source type: %s",
      fn_name,
      show_ValueType(source.type)
    );
    goto fail;

  fail:
    return false;
}

bool convert_scalar_value(
  Value source,
  ValueType target_type,
  char (*text)[NUMBER_TEXT_CAPACITY],
  Value *result,
  const char *fn_name,
  char (*fail_msg)[ERR_MSG_SIZE]
) {
  return convert_scalar_value_with_memory(
    NULL,
    source,
    target_type,
    text,
    result,
    fn_name,
    fail_msg
  );
}

// (type) — Explicit scalar type conversion
Datum std_type(Interpreter *interpreter, const Datum *args, size_t argc) {
  Datum return_value = { .kind = SYM_EMPTY };
  char fail_msg[ERR_MSG_SIZE] = {'\0'};
  const char fn_name[] = "type";
  char text[NUMBER_TEXT_CAPACITY] = {'\0'};

  if (!validate_argc(interpreter, fn_name, &fail_msg, 2, argc)) return return_value;
  if (
    args[0].kind != SYM_VARIABLE ||
    args[0].as.value.type != TYPE_U32 ||
    args[1].kind != SYM_VARIABLE
  ) {
    snprintf(
      fail_msg, sizeof(fail_msg),
      "(%s) expects a u32 type identifier and a scalar value",
      fn_name
    );
    goto fail;
  }

  uint32_t type_id = args[0].as.value.as.u32;
  Value source = args[1].as.value;
  ValueType target_type;

  switch (type_id) {
    case TYPE_U32: target_type = TYPE_U32; break;
    case TYPE_I32: target_type = TYPE_I32; break;
    case TYPE_F32: target_type = TYPE_F32; break;
    case TYPE_STRING: target_type = TYPE_STRING; break;
    default:
      snprintf(
        fail_msg,
        sizeof(fail_msg),
        "(%s) unknown target type identifier: %" PRIu32,
        fn_name,
        type_id
      );
      goto fail;
  }

  Value converted = {0};
  if (!convert_scalar_value_with_memory(
    &interpreter->memory,
    source,
    target_type,
    &text,
    &converted,
    fn_name,
    &fail_msg
  ))
    goto fail;

  if (target_type == TYPE_STRING && source.type != TYPE_STRING) {
    size_t size = converted.as.string.length + 1u; // +1 for `\0`
    char *data = allocate_runtime_data(interpreter, size);
    if (data == NULL) {
      snprintf(
        fail_msg,
        sizeof(fail_msg),
        "(%s) runtime allocation failed (OOM or allocation capacity reached)",
        fn_name
      );
      goto fail;
    }
    memcpy(data, text, size);
    converted.as.string.data = data;
    converted.as.string.base = data;
  }

  memory_shred(&interpreter->memory, text, sizeof(text));
  return (Datum) { .kind = SYM_VARIABLE, .as.value = converted };

  fail:
    report_evaluation_failure(interpreter, fail_msg);
    memory_shred(&interpreter->memory, fail_msg, sizeof(fail_msg));
    memory_shred(&interpreter->memory, text, sizeof(text));
    return return_value;
}

// (type-of) — Get the `ValueType` of a primitive value or string
Datum std_type_of(Interpreter *interpreter, const Datum *args, size_t argc) {
  Datum return_value = { .kind = SYM_EMPTY };
  char fail_msg[ERR_MSG_SIZE] = {'\0'};
  const char fn_name[] = "type-of";

  if (!validate_argc(interpreter, fn_name, &fail_msg, 1, argc)) return return_value;

  ValueType type;
  switch (args[0].kind) {
    case SYM_EMPTY: type = TYPE_VOID; break;
    case SYM_VARIABLE: type = args[0].as.value.type; break;
    default:
      snprintf(
        fail_msg,
        sizeof(fail_msg),
        "(%s) expects a primitive value or string, got instead: %s",
        fn_name,
        show_SymbolKind(args[0].kind)
      );
      goto fail;
  }

  return_value = (Datum) {
    .kind = SYM_VARIABLE,
    .as.value = { .type = TYPE_U32, .as.u32 = (uint32_t)type },
  };

  return return_value;

  fail:
    report_evaluation_failure(interpreter, fail_msg);
    memory_shred(&interpreter->memory, fail_msg, sizeof(fail_msg));
    return return_value;
}

// (kind-of) — Get the `SymbolKind` of a registered name
Datum std_kind_of(Interpreter *interpreter, const Datum *args, size_t argc) {
  Datum return_value = { .kind = SYM_EMPTY };
  char fail_msg[ERR_MSG_SIZE] = {'\0'};
  const char fn_name[] = "kind-of";
  char symbol_name[SYMBOL_NAME_SIZE] = {'\0'};

  if (!validate_argc(interpreter, fn_name, &fail_msg, 1, argc)) return return_value;

  if (!get_variable_name(&args[0], &symbol_name)) {
    snprintf(fail_msg, sizeof(fail_msg), "(%s) invalid variable name", fn_name);
    goto fail;
  }

  const Symbol *symbol = symbol_lookup_introspection_cached(
    interpreter,
    symbol_name,
    &args[0].as.value.as.string
  );

  return_value = (Datum) {
    .kind = SYM_VARIABLE,
    .as.value = {
      .type = TYPE_U32,
      .as.u32 = (uint32_t)(symbol == NULL ? SYM_EMPTY : symbol->kind),
    },
  };

  return return_value;

  fail:
    report_evaluation_failure(interpreter, fail_msg);
    memory_shred(&interpreter->memory, fail_msg, sizeof(fail_msg));
    return return_value;
}
