#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../../src/storage.h"
#include "../../src/evaluate.h"
#include "../../src/stdlib-strings.h"

static Datum u32_datum(uint32_t value) {
  return (Datum) {
    .kind = SYM_VARIABLE,
    .as.value = { .type = TYPE_U32, .as.u32 = value },
  };
}

static String expect_string(Datum datum, size_t length) {
  assert(datum.kind == SYM_VARIABLE);
  assert(datum.as.value.type == TYPE_STRING);
  String string = datum.as.value.as.string;
  assert(string.data != NULL);
  assert(string.data == string.base);
  assert(string.length == length);
  assert(!string.immutable_ref);
  assert(string.nul_terminated);
  assert(string.data[length] == '\0');
  return string;
}

static void check_failure(
  Interpreter *interpreter,
  const Datum *args,
  size_t argc,
  const char *diagnostic
) {
  // Even when an invalid byte follows valid bytes, the constructor must
  // report failure without consuming a runtime allocation slot.
  uint32_t count = interpreter->runtime_allocation_count;
  Datum result = std_str_from_chars(interpreter, args, argc);
  assert(result.kind == SYM_EMPTY);
  assert(interpreter->eval_outcome.kind == EVAL_FAIL);
  assert(strstr(interpreter->eval_outcome.as.fail_msg, diagnostic) != NULL);
  assert(interpreter->runtime_allocation_count == count);
}

int main(void) {
  static Expression expressions[128] = {0};
  static ExpressionAllocation expression_allocations[128] = {0};
  static Symbol symbols[256] = {0};
  static EvalRuntimeAllocation allocations[3] = {0};
  static uint32_t deferred[16] = {0};
  InterpreterStorage storage = {
    .expressions = expressions,
    .expression_capacity = 128,
    .expression_allocations = expression_allocations,
    .expression_allocation_capacity = 128,
    .symbols = symbols,
    .symbol_capacity = 256,
    .runtime_allocations = allocations,
    .runtime_allocation_capacity = 3,
    .deferred_expression_indices = deferred,
    .deferred_expression_capacity = 16,
  };
  Interpreter interpreter = {0};
  assert(configure_interpreter_storage(&interpreter, &storage));

  // Exercise every possible byte directly, including values that are not
  // standalone UTF-8 characters. There is only one backing allocation.
  Datum bytes[256] = {0};
  for (uint32_t i = 0; i < 256u; ++i) {
    bytes[i] = u32_datum(i);
  }
  String all = expect_string(std_str_from_chars(&interpreter, bytes, 256), 256);
  assert(interpreter.runtime_allocation_count == 1);
  assert(allocations[0].data == all.base);
  assert(allocations[0].size == 257); // 256 content bytes and the trailing NUL.
  for (uint32_t i = 0; i < 256u; ++i) {
    assert((unsigned char)all.data[i] == i);
  }

  // Empty construction still owns a one-byte, NUL-terminated allocation.
  String empty = expect_string(std_str_from_chars(&interpreter, NULL, 0), 0);
  assert(interpreter.runtime_allocation_count == 2);
  assert(allocations[1].data == empty.base);
  assert(allocations[1].size == 1);

  // Validate invalid inputs while another slot is still available.
  Datum invalid[] = { u32_datum(65), u32_datum(256) };
  check_failure(&interpreter, invalid, 2, "out of range");
  invalid[1] = u32_datum(UINT32_MAX);
  check_failure(&interpreter, invalid, 2, "out of range");
  invalid[1].as.value = (Value) { .type = TYPE_I32, .as.i32 = 65 };
  check_failure(&interpreter, invalid, 2, "u32 bytes");
  invalid[1].as.value = (Value) { .type = TYPE_F32, .as.f32 = 65.0f };
  check_failure(&interpreter, invalid, 2, "u32 bytes");
  invalid[1].as.value = (Value) { .type = TYPE_STRING };
  check_failure(&interpreter, invalid, 2, "u32 bytes");
  invalid[1].kind = SYM_ARRAY;
  check_failure(&interpreter, invalid, 2, "u32 bytes");

  // Use the last allocation slot, then verify that another valid call fails
  // cleanly without altering any of the existing string storage.
  Datum a = u32_datum(65);
  String single = expect_string(std_str_from_chars(&interpreter, &a, 1), 1);
  assert(interpreter.runtime_allocation_count == 3);
  assert(allocations[2].data == single.base);
  assert(allocations[2].size == 2);
  assert(single.data[0] == 'A');
  check_failure(&interpreter, &a, 1, "runtime allocation failed");
  assert(single.data[0] == 'A');
  assert(empty.data[0] == '\0');
  assert((unsigned char)all.data[255] == 255u);

  clean_evaluation(&interpreter);
  assert(interpreter.runtime_allocation_count == 0);
  puts("String from chars tests passed");
  return 0;
}
