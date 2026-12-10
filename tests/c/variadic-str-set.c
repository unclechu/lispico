#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../../src/storage.h"
#include "../../src/evaluate.h"
#include "../../src/stdlib-strings.h"

static Datum string_datum(const char *data, const char *base, size_t length) {
  return (Datum) {
    .kind = SYM_VARIABLE,
    .as.value = {
      .type = TYPE_STRING,
      .as.string = {
        .data = data,
        .base = base,
        .length = length,
        .immutable_ref = true,
      },
    },
  };
}

static Datum byte_datum(uint32_t byte) {
  return (Datum) {
    .kind = SYM_VARIABLE,
    .as.value = { .type = TYPE_U32, .as.u32 = byte },
  };
}

static void check_success(
  Interpreter *interpreter,
  const Datum *args,
  size_t argc,
  const char *buffer,
  const char *expected,
  size_t length
) {
  Datum result = std_str_set(interpreter, args, argc);
  assert(interpreter->eval_outcome.kind == EVAL_OK);
  assert(result.kind == SYM_VARIABLE);
  assert(result.as.value.type == TYPE_STRING);
  assert(result.as.value.as.string.data == buffer);
  assert(result.as.value.as.string.base == buffer);
  assert(result.as.value.as.string.length == length);
  assert(result.as.value.as.string.nul_terminated);
  assert(!result.as.value.as.string.immutable_ref);
  assert(memcmp(buffer, expected, length) == 0);
  assert(buffer[length] == '\0');
  assert(interpreter->runtime_allocation_count == 1);
}

static void check_failure(
  Interpreter *interpreter,
  const Datum *args,
  size_t argc,
  const char *buffer,
  const char *expected,
  size_t length,
  const char *diagnostic
) {
  Datum result = std_str_set(interpreter, args, argc);
  assert(result.kind == SYM_EMPTY);
  assert(interpreter->eval_outcome.kind == EVAL_FAIL);
  assert(strstr(interpreter->eval_outcome.as.fail_msg, diagnostic) != NULL);
  assert(memcmp(buffer, expected, length) == 0);
  assert(buffer[length] == '\0');
  assert(interpreter->runtime_allocation_count == 1);
  interpreter->eval_outcome = (EvalOutcome) {0};
}

// A deterministic pseudo-random sequence covers arbitrary fragment layouts
// without depending on the C library’s random number generator.
static uint32_t next_number(uint32_t *state) {
  *state = (*state * 1664525u) + 1013904223u;
  return *state >> 8;
}

int main(void) {
  static Expression expressions[16] = {0};
  static ExpressionAllocation expression_allocations[16] = {0};
  static Symbol symbols[32] = {0};
  static EvalRuntimeAllocation allocations[1] = {0};
  static uint32_t deferred[16] = {0};
  InterpreterStorage storage = {
    .expressions = expressions,
    .expression_capacity = 16,
    .expression_allocations = expression_allocations,
    .expression_allocation_capacity = 16,
    .symbols = symbols,
    .symbol_capacity = 32,
    .runtime_allocations = allocations,
    .runtime_allocation_capacity = 1,
    .deferred_expression_indices = deferred,
    .deferred_expression_capacity = 16,
  };
  Interpreter interpreter = {0};
  assert(configure_interpreter_storage(&interpreter, &storage));

  // Fill the only runtime allocation slot. All writes, including aliasing
  // cycles, must succeed without allocating any additional runtime data.
  const size_t length = 32;
  char *buffer = allocate_runtime_data(&interpreter, length + 1);
  assert(buffer != NULL);
  Symbol *symbol = symbol_define(&interpreter, "buffer", SYM_VARIABLE);
  assert(symbol != NULL);
  symbol->as.variable = (Value) {
    .type = TYPE_STRING,
    .as.string = {
      .data = buffer,
      .base = buffer,
      .length = length,
      .nul_terminated = true,
    },
  };
  char original[33] = "0123456789abcdefghijklmnopqrstuv";
  memcpy(buffer, original, sizeof(original));
  Datum args[16] = { string_datum("buffer", "buffer", 6) };

  // A name alone is invalid. The indexed no-op is valid, including at the
  // end boundary, while an explicit empty full replacement zero-fills.
  check_failure(&interpreter, args, 0, buffer, original, length, "at least 2 arguments");
  check_failure(&interpreter, args, 1, buffer, original, length, "at least 2 arguments");
  args[1] = byte_datum(0);
  check_success(&interpreter, args, 2, buffer, original, length);
  args[1] = byte_datum((uint32_t)length);
  check_success(&interpreter, args, 2, buffer, original, length);
  args[1] = string_datum(NULL, NULL, 0);
  args[2] = string_datum("", "", 0);
  char zeroes[32] = {0};
  check_success(&interpreter, args, 3, buffer, zeroes, length);
  memcpy(buffer, original, sizeof(original));

  // Invalid later fragments, combined bounds, and invalid empty ranges must
  // fail before touching any bytes of the destination.
  args[1] = byte_datum(1);
  args[2] = string_datum("ab", "ab", 2);
  args[3] = byte_datum(256);
  check_failure(&interpreter, args, 4, buffer, original, length, "between 0 and 255");
  args[3] = (Datum) { .kind = SYM_EMPTY };
  check_failure(&interpreter, args, 4, buffer, original, length, "u32 byte or string");
  args[3] = string_datum(NULL, NULL, 1);
  check_failure(&interpreter, args, 4, buffer, original, length, "invalid source string");
  args[3] = string_datum(buffer, buffer, length - 2);
  check_failure(&interpreter, args, 4, buffer, original, length, "out of bounds");
  args[1] = byte_datum(UINT32_MAX);
  check_failure(&interpreter, args, 2, buffer, original, length, "out of bounds");
  args[1] = string_datum("a", "a", 1);
  args[2] = byte_datum(65);
  check_failure(&interpreter, args, 3, buffer, original, length, "only strings");
  args[2] = string_datum(buffer, buffer, length);
  check_failure(&interpreter, args, 3, buffer, original, length, "out of bounds");
  args[1] = byte_datum(0);
  symbol->frozen = true;
  check_failure(&interpreter, args, 2, buffer, original, length, "frozen");
  symbol->frozen = false;
  symbol->as.variable.as.string.immutable_ref = true;
  check_failure(&interpreter, args, 2, buffer, original, length, "immutable string reference");
  symbol->as.variable.as.string.immutable_ref = false;

  // Exercise an in-place rotation of the entire buffer (one long cycle).
  args[1] = string_datum(buffer + 1, buffer, length - 1);
  args[2] = string_datum(buffer, buffer, 1);
  char expected[32];
  memcpy(expected, original + 1, length - 1);
  expected[length - 1] = original[0];
  check_success(&interpreter, args, 3, buffer, expected, length);

  // A cycle can have additional dependents. Both copies of the original
  // first byte must survive the swap, even though its own slot changes.
  memcpy(buffer, original, sizeof(original));
  args[1] = byte_datum(0);
  args[2] = string_datum(buffer + 2, buffer, 2);
  args[3] = string_datum(buffer, buffer, 1);
  args[4] = string_datum(buffer, buffer, 1);
  memcpy(expected, original, length);
  memcpy(expected, "2300", 4);
  check_success(&interpreter, args, 5, buffer, expected, length);

  // The evaluator’s maximum argument count is usable without allocations.
  // Two arguments identify the variable and starting index.
  Datum max_args[EVAL_ARG_CAPACITY] = { string_datum("buffer", "buffer", 6) };
  max_args[1] = byte_datum(0);
  memcpy(expected, buffer, length);
  size_t max_count = EVAL_ARG_CAPACITY;
  if (max_count > length + 2) max_count = length + 2;
  for (size_t i = 2; i < max_count; ++i) {
    max_args[i] = byte_datum((uint32_t)(i + 128));
    ((unsigned char *)expected)[i - 2] = (unsigned char)(i + 128);
  }
  check_success(&interpreter, max_args, max_count, buffer, expected, length);

  // Compare many aliased writes against independently concatenated snapshots.
  // The reference uses the original bytes, not any intermediate buffer state.
  // This covers overlapping shifts, cycles, duplicate reads, independent
  // sources, zero-length fragments, partial ranges, and full replacements.
  uint32_t state = 123456789u;
  for (size_t trial = 0; trial < 20000; ++trial) {
    for (size_t i = 0; i < length; ++i) {
      ((unsigned char *)original)[i] = (unsigned char)next_number(&state);
    }
    memcpy(buffer, original, sizeof(original));
    memcpy(expected, original, length);
    bool indexed = (next_number(&state) % 2) != 0;
    size_t index = indexed ? next_number(&state) % (length + 1) : 0;
    size_t argc = 1;
    if (indexed) {
      args[argc] = byte_datum((uint32_t)index);
      argc += 1;
    }
    size_t fragment_count = next_number(&state) % 12;
    size_t written = 0;
    for (size_t i = 0; i < fragment_count; ++i) {
      size_t remaining = length - index - written;
      uint32_t kind = next_number(&state) % 3;
      if (indexed && remaining != 0 && kind == 0) {
        uint32_t byte = next_number(&state) % 256;
        args[argc] = byte_datum(byte);
        ((unsigned char *)expected)[index + written] = (unsigned char)byte;
        written += 1;
      } else {
        size_t start = next_number(&state) % (length + 1);
        size_t maximum = length - start;
        if (maximum > remaining) maximum = remaining;
        size_t size = next_number(&state) % (maximum + 1);
        if (kind == 1) {
          args[argc] = string_datum(original + start, original, size);
        } else {
          args[argc] = string_datum(buffer + start, buffer, size);
        }
        memcpy(expected + index + written, original + start, size);
        written += size;
      }
      argc += 1;
    }
    if (argc == 1) {
      // A full replacement must contain at least one string.
      check_failure(&interpreter, args, argc, buffer, original, length, "at least 2 arguments");
    } else {
      if (!indexed) memset(expected + written, 0, length - written);
      check_success(&interpreter, args, argc, buffer, expected, length);
    }
  }

  destroy_interpreter_storage(&interpreter);
  puts("Variadic str-set tests passed");
  return 0;
}
