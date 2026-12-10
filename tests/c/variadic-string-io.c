// Verify multi-part file output and bounded failure messages without
// creating a concatenated content allocation.
#define _POSIX_C_SOURCE 200809L

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../../src/storage.h"
#include "../../src/parse.h"
#include "../../src/evaluate.h"
#include "../../src/stdlib-file-io.h"

static void configure_file_io(EvalSettingsInterface *interface) {
  Interpreter *interpreter = interface->interpreter;
  const char *symbol_name;
  POPULATE_STDLIB_FILE_IO();
  return;

  symbol_define_fail:
    interface->report_failure(interface, "Could not register file I/O functions");
    return;
}

static EvalOutcome run_program(Interpreter *interpreter, const char *source) {
  char parse_error[ERR_MSG_SIZE] = {'\0'};
  bool parsed = parse_source(interpreter, source, strlen(source), &parse_error);
  if (!parsed) fprintf(stderr, "Parse failed: %s\n", parse_error);
  assert(parsed);

  EvalOutcome result = evaluate(interpreter, configure_file_io, NULL);
  clean_evaluation(interpreter);
  clean_symbols(interpreter);
  clean_expressions(interpreter);
  return result;
}

static void check_file(const char *filename, const char *expected, size_t expected_length) {
  FILE *file = fopen(filename, "rb");
  assert(file != NULL);
  assert(fseek(file, 0, SEEK_END) == 0);
  long length = ftell(file);
  assert(length >= 0);
  assert((size_t)length == expected_length);
  assert(fseek(file, 0, SEEK_SET) == 0);
  char *data = malloc(expected_length == 0 ? 1 : expected_length);
  assert(data != NULL);
  assert(fread(data, 1, expected_length, file) == expected_length);
  assert(memcmp(data, expected, expected_length) == 0);
  free(data);
  assert(fclose(file) == 0);
}

int main(void) {
  static Expression expressions[1024] = {0};
  static ExpressionAllocation expression_allocations[512] = {0};
  static Symbol symbols[512] = {0};
  static EvalRuntimeAllocation runtime_allocations[256] = {0};
  static uint32_t deferred_indices[64] = {0};
  InterpreterStorage storage = {
    .expressions = expressions,
    .expression_capacity = 1024,
    .expression_allocations = expression_allocations,
    .expression_allocation_capacity = 512,
    .symbols = symbols,
    .symbol_capacity = 512,
    .runtime_allocations = runtime_allocations,
    .runtime_allocation_capacity = 256,
    .deferred_expression_indices = deferred_indices,
    .deferred_expression_capacity = 64,
  };
  Interpreter interpreter = {0};
  assert(configure_interpreter_storage(&interpreter, &storage));

  char filename[] = "/tmp/lispico-variadic-io-XXXXXX";
  int fd = mkstemp(filename);
  assert(fd >= 0);
  assert(close(fd) == 0);

  char source[9000] = {'\0'};
  snprintf(
    source,
    sizeof(source),
    "(write-file \"%s\" \"A\" \"\\0B\" \"\" \"C\")",
    filename
  );
  EvalOutcome outcome = run_program(&interpreter, source);
  if (outcome.kind != EVAL_OK) fprintf(stderr, "Initial write failed: %s\n", outcome.as.fail_msg);
  assert(outcome.kind == EVAL_OK);
  const char expected_with_nul[] = {'A', '\0', 'B', 'C'};
  check_file(filename, expected_with_nul, sizeof(expected_with_nul));

  // Invalid later arguments must not truncate an already written file.
  snprintf(
    source,
    sizeof(source),
    "(write-file \"%s\" \"would truncate\" 123)",
    filename
  );
  outcome = run_program(&interpreter, source);
  assert(outcome.kind == EVAL_FAIL);
  assert(strstr(outcome.as.fail_msg, "argument 3") != NULL);
  check_file(filename, expected_with_nul, sizeof(expected_with_nul));

  snprintf(
    source,
    sizeof(source),
    "(write-file \"%s\" \"would truncate\" (arr 1 2))",
    filename
  );
  outcome = run_program(&interpreter, source);
  assert(outcome.kind == EVAL_FAIL);
  assert(strstr(outcome.as.fail_msg, "argument 3") != NULL);
  check_file(filename, expected_with_nul, sizeof(expected_with_nul));

  // Long content crosses the 4096-byte write boundary, and later fragments
  // follow it directly without separators or a combined allocation.
  int length = snprintf(source, sizeof(source), "(write-file \"%s\"", filename);
  assert(length > 0);
  size_t used = (size_t)length;
  const size_t fragment_length = 230;
  const size_t fragment_count = 24;
  for (size_t i = 0; i < fragment_count; ++i) {
    assert(used + fragment_length + 3 < sizeof(source));
    source[used] = ' ';
    used += 1;
    source[used] = '"';
    used += 1;
    memset(source + used, 'x', fragment_length);
    used += fragment_length;
    source[used] = '"';
    used += 1;
  }
  strcpy(source + used, " \"!\" \"\")");
  outcome = run_program(&interpreter, source);
  assert(outcome.kind == EVAL_OK);
  char expected_large[5521];
  memset(expected_large, 'x', 5520);
  expected_large[5520] = '!';
  check_file(filename, expected_large, sizeof(expected_large));

  // Empty fragments still produce an empty file, without a content buffer.
  snprintf(source, sizeof(source), "(write-file \"%s\" \"\" \"\")", filename);
  outcome = run_program(&interpreter, source);
  assert(outcome.kind == EVAL_OK);
  check_file(filename, "", 0);

  // Append mode must preserve every existing byte, including embedded NULs.
  snprintf(source, sizeof(source), "(write-file \"%s\" \"A\\0B\")", filename);
  outcome = run_program(&interpreter, source);
  assert(outcome.kind == EVAL_OK);
  snprintf(
    source,
    sizeof(source),
    "(append-file \"%s\" \"C\" \"\" \"\\0D\")",
    filename
  );
  outcome = run_program(&interpreter, source);
  assert(outcome.kind == EVAL_OK);
  assert(outcome.result.kind == SYM_EMPTY);
  const char expected_appended[] = {'A', '\0', 'B', 'C', '\0', 'D'};
  check_file(filename, expected_appended, sizeof(expected_appended));

  // Empty fragments must not truncate an existing file.
  snprintf(source, sizeof(source), "(append-file \"%s\" \"\" \"\")", filename);
  outcome = run_program(&interpreter, source);
  assert(outcome.kind == EVAL_OK);
  check_file(filename, expected_appended, sizeof(expected_appended));

  // Validate every fragment before appending anything to the destination.
  snprintf(source, sizeof(source), "(append-file \"%s\" \"bad\" 123)", filename);
  outcome = run_program(&interpreter, source);
  assert(outcome.kind == EVAL_FAIL);
  assert(strstr(outcome.as.fail_msg, "(append-file)") != NULL);
  assert(strstr(outcome.as.fail_msg, "argument 3") != NULL);
  check_file(filename, expected_appended, sizeof(expected_appended));

  // A failed validation must not create a missing destination either.
  assert(unlink(filename) == 0);
  outcome = run_program(&interpreter, source);
  assert(outcome.kind == EVAL_FAIL);
  assert(access(filename, F_OK) == -1);

  // An empty append still creates the destination when it does not exist.
  snprintf(source, sizeof(source), "(append-file \"%s\" \"\")", filename);
  outcome = run_program(&interpreter, source);
  assert(outcome.kind == EVAL_OK);
  check_file(filename, "", 0);

  // Nonempty content also creates a missing file, then subsequent calls append.
  assert(unlink(filename) == 0);
  snprintf(source, sizeof(source), "(append-file \"%s\" \"first\")", filename);
  outcome = run_program(&interpreter, source);
  assert(outcome.kind == EVAL_OK);
  check_file(filename, "first", 5);
  outcome = run_program(&interpreter, source);
  assert(outcome.kind == EVAL_OK);
  check_file(filename, "firstfirst", 10);

  // The shared writer must still truncate when invoked through (write-file).
  snprintf(source, sizeof(source), "(write-file \"%s\" \"new\")", filename);
  outcome = run_program(&interpreter, source);
  assert(outcome.kind == EVAL_OK);
  check_file(filename, "new", 3);

  // Failure messages concatenate directly into their bounded destination.
  outcome = run_program(&interpreter, "(fail \"a\" \"\" \"b\")");
  assert(outcome.kind == EVAL_FAIL);
  assert(strcmp(outcome.as.fail_msg, "(fail) evaluation failed: ab") == 0);

  strcpy(source, "(fail");
  used = strlen(source);
  for (size_t i = 0; i < 13; ++i) {
    source[used] = ' ';
    used += 1;
    source[used] = '"';
    used += 1;
    memset(source + used, 'z', fragment_length);
    used += fragment_length;
    source[used] = '"';
    used += 1;
  }
  strcpy(source + used, " \"tail\")");
  outcome = run_program(&interpreter, source);
  assert(outcome.kind == EVAL_FAIL);
  assert(strlen(outcome.as.fail_msg) == ERR_MSG_SIZE - 1);
  assert(strncmp(outcome.as.fail_msg, "(fail) evaluation failed: ", 26) == 0);
  assert(outcome.as.fail_msg[ERR_MSG_SIZE - 2] == 'z');

  assert(unlink(filename) == 0);
  puts("Variadic string I/O tests passed");
  return 0;
}
