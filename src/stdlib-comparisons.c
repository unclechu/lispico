#include <string.h>

#include "stdlib-comparisons.h"
#include "stdlib-validation-utils.h"
#include "symbol-error.h"
#include "symbol-print.h"

static int compare_strings(String a, String b) {
  size_t min_length = a.length < b.length ? a.length : b.length;
  int comparison = 0;
  if (min_length != 0) comparison = memcmp(a.data, b.data, min_length);
  if (comparison != 0) return comparison;
  if (a.length < b.length) return -1;
  if (a.length > b.length) return 1;
  return 0;
}

// Keep each comparison in the operands’ native type. In particular, do not
// reduce floating-point comparisons to a three-way ordering: unordered values
// must retain the semantics of C’s individual comparison operators.
#define COMPARE_SCALAR_VALUES(a, b) \
  switch (operation) { \
    case SCALAR_COMPARISON_EQUAL: \
      *truth = (a) == (b); \
      return true; \
    case SCALAR_COMPARISON_NOT_EQUAL: \
      *truth = (a) != (b); \
      return true; \
    case SCALAR_COMPARISON_LESS: \
      *truth = (a) < (b); \
      return true; \
    case SCALAR_COMPARISON_LESS_EQUAL: \
      *truth = (a) <= (b); \
      return true; \
    case SCALAR_COMPARISON_GREATER: \
      *truth = (a) > (b); \
      return true; \
    case SCALAR_COMPARISON_GREATER_EQUAL: \
      *truth = (a) >= (b); \
      return true; \
    default: \
      return false; \
  }

bool compare_scalar_values(Value a, Value b, ScalarComparison operation, bool *truth) {
  if (a.type != b.type) return false;

  switch (a.type) {
    case TYPE_U32:
      COMPARE_SCALAR_VALUES(a.as.u32, b.as.u32);
    case TYPE_I32:
      COMPARE_SCALAR_VALUES(a.as.i32, b.as.i32);
    case TYPE_F32:
      COMPARE_SCALAR_VALUES(a.as.f32, b.as.f32);
    case TYPE_STRING: {
      // Compare the common byte prefix first, then the lengths. Embedded NUL
      // bytes are meaningful; the string is not a NUL-terminated C string.
      int comparison = compare_strings(a.as.string, b.as.string);
      COMPARE_SCALAR_VALUES(comparison, 0);
    }
    default:
      return false;
  }
}

#undef COMPARE_SCALAR_VALUES

static bool arrays_equal(Array a, Array b) {
  if (a.length != b.length) return false;

  for (uint32_t i = 0; i < a.length; ++i) {
    switch (a.element_type) {
      case TYPE_U32:
        if (((uint32_t *)a.data)[i] != ((uint32_t *)b.data)[i]) return false;
        break;
      case TYPE_I32:
        if (((int32_t *)a.data)[i] != ((int32_t *)b.data)[i]) return false;
        break;
      case TYPE_F32:
        if (((float *)a.data)[i] != ((float *)b.data)[i]) return false;
        break;
      case TYPE_STRING:
        if (compare_strings(((String *)a.data)[i], ((String *)b.data)[i]) != 0) return false;
        break;
      default:
        return false;
    }
  }

  return true;
}

#define ADD_COMPARISON_FN(name, expr_name, op, operation, compare_arrays) \
Datum name(Interpreter *interpreter, const Datum *args, size_t argc) { \
  Datum return_value = { .kind = SYM_EMPTY }; \
  char fail_msg[ERR_MSG_SIZE] = {'\0'}; \
  const char fn_name[] = expr_name; \
  if (!validate_argc(interpreter, fn_name, &fail_msg, 2, argc)) return return_value; \
  if ( \
    compare_arrays && \
    args[0].kind == SYM_ARRAY && \
    args[1].kind == SYM_ARRAY \
  ) { \
    Array a = args[0].as.array, b = args[1].as.array; \
    if (a.element_type != b.element_type) { \
      snprintf( \
        fail_msg, \
        sizeof(fail_msg), \
        "(%s) expects both arrays to have the same element type, got instead: (%s, %s)", \
        fn_name, \
        show_ValueType(a.element_type), \
        show_ValueType(b.element_type) \
      ); \
      report_evaluation_failure(interpreter, fail_msg); \
      return return_value; \
    } \
    if ( \
      a.element_type != TYPE_U32 && \
      a.element_type != TYPE_I32 && \
      a.element_type != TYPE_F32 && \
      a.element_type != TYPE_STRING \
    ) { \
      report_unexpected_value_type(interpreter, fn_name, &fail_msg, a.element_type); \
      return return_value; \
    } \
    return_value.kind = SYM_VARIABLE; \
    return_value.as.value.type = TYPE_U32; \
    return_value.as.value.as.u32 = arrays_equal(a, b) op true; \
    return return_value; \
  } \
  if (!validate_two_same_type_variables_inputs(interpreter, fn_name, &fail_msg, args, argc)) \
    return return_value; \
  bool comparison_result; \
  if (!compare_scalar_values(args[0].as.value, args[1].as.value, operation, &comparison_result)) { \
    report_unexpected_value_type(interpreter, fn_name, &fail_msg, args[0].as.value.type); \
    return return_value; \
  } \
  return_value.kind = SYM_VARIABLE; \
  return_value.as.value.type = TYPE_U32; \
  return_value.as.value.as.u32 = comparison_result; \
  return return_value; \
}

ADD_COMPARISON_FN(std_less, "<", <, SCALAR_COMPARISON_LESS, false)
ADD_COMPARISON_FN(std_less_equal, "<=", <=, SCALAR_COMPARISON_LESS_EQUAL, false)
ADD_COMPARISON_FN(std_greater, ">", >, SCALAR_COMPARISON_GREATER, false)
ADD_COMPARISON_FN(std_greater_equal, ">=", >=, SCALAR_COMPARISON_GREATER_EQUAL, false)
ADD_COMPARISON_FN(std_equal, "==", ==, SCALAR_COMPARISON_EQUAL, true)
ADD_COMPARISON_FN(std_not_equal, "!=", !=, SCALAR_COMPARISON_NOT_EQUAL, true)
