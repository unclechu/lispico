// Exercise native output with no available runtime allocation slots.
#define _POSIX_C_SOURCE 200809L

#include <assert.h>
#include <float.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "../../src/evaluate.h"
#include "../../src/stdlib-assertions.h"
#include "../../src/stdlib-file-io.h"
#include "../../src/stdlib-gc.h"
#include "../../src/stdlib-print.h"
#include "../../src/stdlib-show.h"
#include "../../src/stdlib-types.h"
#include "../../src/storage.h"

static Datum string_datum(String string) {
  return (Datum) {
    .kind = SYM_VARIABLE,
    .as.value = { .type = TYPE_STRING, .as.string = string },
  };
}

static Datum text_datum(const char *text) {
  return string_datum((String) {
    .data = text,
    .base = text,
    .length = strlen(text),
    .nul_terminated = true,
  });
}

static Datum byte_datum(uint32_t byte) {
  return (Datum) {
    .kind = SYM_VARIABLE,
    .as.value = { .type = TYPE_U32, .as.u32 = byte },
  };
}

static Datum array_datum(ValueType type, void *data, uint32_t length) {
  return (Datum) {
    .kind = SYM_ARRAY,
    .as.array = {
      .element_type = type,
      .data = data,
      .base = data,
      .length = length,
    },
  };
}

static void check_string(Datum datum, const char *expected) {
  assert(datum.kind == SYM_VARIABLE);
  assert(datum.as.value.type == TYPE_STRING);
  String string = datum.as.value.as.string;
  size_t length = strlen(expected);
  assert(string.length == length);
  if (length != 0) assert(memcmp(string.data, expected, length) == 0);
}

static void check_success(
  Interpreter *interpreter,
  NativeFunction function,
  const Datum *args,
  size_t argc
) {
  Datum result = function(interpreter, args, argc);
  assert(result.kind == SYM_EMPTY);
  assert(interpreter->eval_outcome.kind == EVAL_OK);
  assert(interpreter->runtime_allocation_count == 1);
}

static void check_failure(
  Interpreter *interpreter,
  NativeFunction function,
  const Datum *args,
  size_t argc,
  const char *expected
) {
  Datum result = function(interpreter, args, argc);
  assert(result.kind == SYM_EMPTY);
  assert(interpreter->eval_outcome.kind == EVAL_FAIL);
  if (strstr(interpreter->eval_outcome.as.fail_msg, expected) == NULL) {
    fprintf(stderr, "Expected “%s”, got “%s”\n", expected, interpreter->eval_outcome.as.fail_msg);
    assert(false);
  }
  assert(interpreter->runtime_allocation_count == 1);
  interpreter->eval_outcome = (EvalOutcome) {0};
}

static void check_contents(FILE *file, const char *expected, size_t length) {
  assert(fseek(file, 0, SEEK_SET) == 0);
  for (size_t i = 0; i < length; ++i) {
    assert(fgetc(file) == (unsigned char)expected[i]);
  }
  assert(fgetc(file) == EOF);
  assert(!ferror(file));
}

static void check_file(const char *filename, const char *expected, size_t length) {
  FILE *file = fopen(filename, "rb");
  assert(file != NULL);
  check_contents(file, expected, length);
  assert(fclose(file) == 0);
}

static void check_streams(Interpreter *interpreter, Datum array, Datum text) {
  // Retain the process-wide stream objects while redirecting their output.
  FILE *out = tmpfile();
  FILE *err = tmpfile();
  assert(out != NULL && err != NULL);
  int original_out = dup(STDOUT_FILENO);
  int original_err = dup(STDERR_FILENO);
  assert(original_out >= 0 && original_err >= 0);
  assert(fflush(stdout) == 0 && fflush(stderr) == 0);
  assert(dup2(fileno(out), STDOUT_FILENO) >= 0);
  assert(dup2(fileno(err), STDERR_FILENO) >= 0);

  Datum args[] = {
    byte_datum(65),
    byte_datum(0),
    byte_datum(255),
  };
  check_success(interpreter, std_print_chars, args, 3);
  check_success(interpreter, std_println_chars, NULL, 0);
  check_success(interpreter, std_eprint_chars, args, 3);
  check_success(interpreter, std_eprintln_chars, args, 1);

  args[0] = text;
  args[1] = array;
  args[2] = byte_datum(42);
  check_success(interpreter, std_print_poly, args, 3);
  check_success(interpreter, std_println_poly, NULL, 0);
  check_success(interpreter, std_eprint_poly, args, 3);
  check_success(interpreter, std_eprintln_poly, NULL, 0);

  // Invalid later arguments must not produce partial output or a newline.
  args[0] = byte_datum(65);
  args[1] = byte_datum(256);
  check_failure(interpreter, std_println_chars, args, 2, "out of range");
  check_failure(interpreter, std_eprint_chars, args, 2, "out of range");
  args[1] = (Datum) {
    .kind = SYM_VARIABLE,
    .as.value = { .type = TYPE_I32, .as.i32 = 65 },
  };
  check_failure(interpreter, std_print_chars, args, 2, "u32 byte");
  args[1].as.value = (Value) { .type = TYPE_F32, .as.f32 = 65.0f };
  check_failure(interpreter, std_eprintln_chars, args, 2, "u32 byte");
  args[1].as.value = (Value) { .type = TYPE_VOID };
  check_failure(interpreter, std_print_poly, args, 2, "argument 2");
  args[1] = (Datum) { .kind = SYM_EMPTY };
  check_failure(interpreter, std_print_poly, args, 2, "argument 2");
  check_failure(interpreter, std_eprintln_poly, args, 2, "argument 2");
  check_failure(interpreter, std_print_chars, NULL, 0, "at least 1 argument");
  check_failure(interpreter, std_eprint_poly, NULL, 0, "at least 1 argument");

  args[0] = byte_datum(16);
  check_failure(interpreter, std_set_stdout_buffering, args, 1, "already been used");
  check_failure(interpreter, std_set_stderr_buffering, args, 1, "already been used");
  assert(fflush(stdout) == 0 && fflush(stderr) == 0);
  assert(dup2(original_out, STDOUT_FILENO) >= 0);
  assert(dup2(original_err, STDERR_FILENO) >= 0);
  assert(close(original_out) == 0 && close(original_err) == 0);

  const char expected_out[] = "A\0\xFF\nabc[\"abc\\0def\", \"\"]42\n";
  const char expected_err[] = "A\0\xFF" "A\nabc[\"abc\\0def\", \"\"]42\n";
  check_contents(out, expected_out, sizeof(expected_out) - 1);
  check_contents(err, expected_err, sizeof(expected_err) - 1);
  assert(fclose(out) == 0 && fclose(err) == 0);
}

static void check_files(Interpreter *interpreter, Datum array, Datum text) {
  char filename[] = "/tmp/lispico-output-representations-XXXXXX";
  int fd = mkstemp(filename);
  assert(fd >= 0);
  assert(close(fd) == 0);
  Datum args[] = {
    text_datum(filename),
    byte_datum(0),
    byte_datum(255),
    byte_datum(1),
  };
  check_success(interpreter, std_write_file_chars, args, 4);
  check_success(interpreter, std_append_file_chars, args, 3);
  const char raw[] = {'\0', '\xFF', '\x01', '\0', '\xFF'};
  check_file(filename, raw, sizeof(raw));

  args[3] = byte_datum(256);
  check_failure(interpreter, std_write_file_chars, args, 4, "out of range");
  check_failure(interpreter, std_append_file_chars, args, 4, "out of range");
  args[3] = text;
  check_failure(interpreter, std_write_file_chars, args, 4, "u32 byte");
  args[3] = (Datum) { .kind = SYM_LABEL };
  check_failure(interpreter, std_write_file_poly, args, 4, "argument 4");
  check_failure(interpreter, std_append_file_poly, args, 4, "argument 4");
  // Even an invalid element late in an array must be detected before opening
  // the file, rather than after a prefix of its representation was written.
  String invalid_elements[] = {
    text.as.value.as.string,
    { .length = 1 },
  };
  args[3] = array_datum(TYPE_STRING, invalid_elements, 2);
  check_failure(interpreter, std_write_file_poly, args, 4, "argument 4");
  check_file(filename, raw, sizeof(raw));

  args[1] = text;
  args[2] = array;
  args[3] = byte_datum(42);
  check_success(interpreter, std_write_file_poly, args, 4);
  check_success(interpreter, std_append_file_poly, args, 3);
  const char expected[] = "abc[\"abc\\0def\", \"\"]42abc[\"abc\\0def\", \"\"]";
  check_file(filename, expected, sizeof(expected) - 1);
  check_failure(interpreter, std_write_file_poly, args, 1, "at least 1 content argument");
  check_failure(interpreter, std_append_file_chars, args, 1, "at least 1 content argument");
  assert(unlink(filename) == 0);
  args[3] = (Datum) { .kind = SYM_EMPTY };
  check_failure(interpreter, std_write_file_poly, args, 4, "argument 4");
  assert(access(filename, F_OK) != 0);
  args[0] = byte_datum(42);
  check_failure(interpreter, std_write_file_poly, args, 2, "string filename");
}

static void check_numeric_format(Interpreter *interpreter, Value value) {
  Datum number = { .kind = SYM_VARIABLE, .as.value = value };
  Datum args[] = {byte_datum(TYPE_STRING), number};
  Datum converted = std_type(interpreter, args, 2);
  assert(interpreter->eval_outcome.kind == EVAL_OK);
  String text = converted.as.value.as.string;
  char expected[NUMBER_TEXT_CAPACITY];
  assert(text.length < sizeof(expected));
  memcpy(expected, text.data, text.length);
  expected[text.length] = '\0';
  clean_evaluation(interpreter);
  Datum result = std_stringify(interpreter, &number, 1);
  assert(interpreter->eval_outcome.kind == EVAL_OK);
  check_string(result, expected);
  assert(interpreter->runtime_allocation_count == 1);
  clean_evaluation(interpreter);
}

// The diagnostic buffer can be filled even when the sole GC slot is in use.
static void check_failure_messages(Interpreter *interpreter, Datum array, Datum text) {
  Datum args[] = {
    text,
    array,
    byte_datum(42),
  };
  check_failure(
    interpreter,
    std_fail_poly,
    args,
    3,
    "(fail-poly) evaluation failed: abc[\"abc\\0def\", \"\"]42"
  );

  // Compare the entire truncated diagnostic, including its terminating NUL.
  char long_text[ERR_MSG_SIZE + 32];
  memset(long_text, 'x', sizeof(long_text));
  long_text[sizeof(long_text) - 1] = '\0';
  args[0] = text_datum(long_text);
  char expected[ERR_MSG_SIZE];
  const char prefix[] = "(fail-poly) evaluation failed: ";
  memset(expected, 'x', sizeof(expected));
  memcpy(expected, prefix, sizeof(prefix) - 1);
  expected[sizeof(expected) - 1] = '\0';
  Datum result = std_fail_poly(interpreter, args, 3);
  assert(result.kind == SYM_EMPTY);
  assert(interpreter->eval_outcome.kind == EVAL_FAIL);
  assert(memcmp(interpreter->eval_outcome.as.fail_msg, expected, sizeof(expected)) == 0);
  assert(interpreter->runtime_allocation_count == 1);
  interpreter->eval_outcome = (EvalOutcome) {0};

  // A single oversized array element must also fit the bounded renderer.
  String element = args[0].as.value.as.string;
  args[0] = array_datum(TYPE_STRING, &element, 1);
  // The representation begins with the opening bracket and quotation mark.
  expected[sizeof(prefix) - 1] = '[';
  expected[sizeof(prefix)] = '"';
  result = std_fail_poly(interpreter, args, 3);
  assert(result.kind == SYM_EMPTY);
  assert(interpreter->eval_outcome.kind == EVAL_FAIL);
  assert(memcmp(interpreter->eval_outcome.as.fail_msg, expected, sizeof(expected)) == 0);
  assert(interpreter->runtime_allocation_count == 1);
  interpreter->eval_outcome = (EvalOutcome) {0};

  // Invalid later arguments still take precedence over message truncation.
  args[2] = (Datum) { .kind = SYM_EMPTY };
  check_failure(interpreter, std_fail_poly, args, 3, "cannot stringify argument 3");
  args[2].kind = SYM_LABEL;
  check_failure(interpreter, std_fail_poly, args, 3, "cannot stringify argument 3");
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

  check_numeric_format(&interpreter, (Value) { .type = TYPE_U32, .as.u32 = UINT32_MAX });
  check_numeric_format(&interpreter, (Value) { .type = TYPE_I32, .as.i32 = INT32_MIN });
  check_numeric_format(&interpreter, (Value) { .type = TYPE_F32, .as.f32 = FLT_MAX });
  check_numeric_format(&interpreter, (Value) { .type = TYPE_F32, .as.f32 = FLT_TRUE_MIN });
  check_numeric_format(&interpreter, (Value) { .type = TYPE_F32, .as.f32 = -0.0f });

  // Array views use only their visible elements, with scalar float formatting.
  float floats[] = {0.0f, 1.25f, 2.5f, 9.0f};
  Datum array_view = array_datum(TYPE_F32, floats + 1, 2);
  array_view.as.array.base = floats;
  array_view.as.array.immutable_ref = true;
  check_string(std_stringify(&interpreter, &array_view, 1), "[1.25, 2.5]");
  assert(interpreter.runtime_allocation_count == 1);
  clean_evaluation(&interpreter);
  Datum empty_array = array_datum(TYPE_U32, NULL, 0);
  check_string(std_stringify(&interpreter, &empty_array, 1), "[]");
  assert(interpreter.runtime_allocation_count == 1);
  clean_evaluation(&interpreter);

  // Fill the only GC slot. Neither output nor standalone stringification
  // may need another slot, even for an interior read-only string view.
  char *data = allocate_runtime_data(&interpreter, 9);
  assert(data != NULL);
  memcpy(data, "!abc\0def", 9);
  Datum text = string_datum((String) {
    .data = data + 1,
    .base = data,
    .length = 7,
    .nul_terminated = true,
    .immutable_ref = true,
  });
  Datum view = std_stringify(&interpreter, &text, 1);
  check_string(view, "abc");
  assert(view.as.value.as.string.base == data);
  assert(view.as.value.as.string.data == (data + 1));
  assert(view.as.value.as.string.immutable_ref);
  assert(!view.as.value.as.string.nul_terminated);
  assert(interpreter.runtime_allocation_count == 1);
  Datum plain = text_datum("plain");
  Datum identity = std_stringify(&interpreter, &plain, 1);
  assert(identity.as.value.as.string.data == plain.as.value.as.string.data);
  assert(identity.as.value.as.string.nul_terminated);
  assert(!identity.as.value.as.string.immutable_ref);
  Datum empty = string_datum((String) {0});
  check_string(std_stringify(&interpreter, &empty, 1), "");
  assert(interpreter.runtime_allocation_count == 1);

  String strings[] = {text.as.value.as.string, {0}};
  Datum array = array_datum(TYPE_STRING, strings, 2);
  check_streams(&interpreter, array, text);
  check_files(&interpreter, array, text);
  check_failure_messages(&interpreter, array, text);
  check_failure(&interpreter, std_stringify, &array, 1, "allocation capacity reached");
  check_failure(&interpreter, std_stringify, &empty, 0, "expects exactly 1 argument");
  Datum missing = { .kind = SYM_EMPTY };
  check_failure(&interpreter, std_stringify, &missing, 1, "cannot stringify");
  missing.kind = SYM_LABEL;
  check_failure(&interpreter, std_stringify, &missing, 1, "cannot stringify");

  // GC must retain the original backing allocation via the shortened view.
  interpreter.eval_outcome.result = view;
  std_gc(&interpreter, NULL, 0);
  assert(interpreter.runtime_allocation_count == 1);
  check_string(view, "abc");
  clean_evaluation(&interpreter);
  assert(interpreter.runtime_allocation_count == 0);
  puts("Output representation tests passed");
  return 0;
}
