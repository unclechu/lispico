// Exercise binary printing without any runtime allocation slots.
#define _POSIX_C_SOURCE 200809L

#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "../../src/stdlib-print.h"
#include "../../src/stdlib-print-bytes.h"
#include "../../src/storage.h"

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
  assert(strstr(interpreter->eval_outcome.as.fail_msg, expected) != NULL);
  interpreter->eval_outcome = (EvalOutcome) {0};
}

int main(void) {
  Interpreter interpreter = {0};
  uint32_t words[] = { 7, 0x12345678, 0xDEADBEEF, 8 };
  Datum args[] = {
    { .kind = SYM_VARIABLE, .as.value = { .type = TYPE_U32, .as.u32 = 0 } },
    { .kind = SYM_ARRAY, .as.array = {
      .element_type = TYPE_U32,
      .length = 2,
      .base = words,
      .data = words + 1,
      .immutable_ref = true,
    } },
    { .kind = SYM_ARRAY, .as.array.element_type = TYPE_F32 },
    { .kind = SYM_ARRAY, .as.array.element_type = TYPE_STRING },
  };

  FILE *output = tmpfile();
  assert(output != NULL);
  int saved = dup(STDOUT_FILENO);
  assert(saved >= 0);
  assert(dup2(fileno(output), STDOUT_FILENO) >= 0);

  check_failure(&interpreter, std_print_bytes, NULL, 0, "expects at least 1");
  check_failure(&interpreter, std_eprint_bytes_be, NULL, 0, "expects at least 1");
  check_failure(&interpreter, std_println_bytes_le, args, 4, "(println-bytes-le) argument 4");

  // Rejected calls leave the stream available for configuration.
  assert(std_set_stdout_buffering(&interpreter, args, 1).kind == SYM_EMPTY);
  assert(interpreter.eval_outcome.kind == EVAL_OK);
  assert(std_println_bytes(&interpreter, args + 1, 2).kind == SYM_EMPTY);
  assert(interpreter.eval_outcome.kind == EVAL_OK);
  assert(fflush(stdout) == 0);
  rewind(output);
  uint32_t actual[2];
  assert(fread(actual, sizeof(actual[0]), 2, output) == 2);
  assert(memcmp(actual, words + 1, sizeof(actual)) == 0);
  assert(fgetc(output) == 0x0A);
  assert(fgetc(output) == EOF && !ferror(output));
  assert(fclose(output) == 0);

  // Redirect unbuffered stdout to a read-only descriptor to force an immediate failure.
  int ends[2];
  assert(pipe(ends) == 0);
  assert(dup2(ends[0], STDOUT_FILENO) >= 0);
  assert(close(ends[0]) == 0 && close(ends[1]) == 0);
  check_failure(&interpreter, std_print_bytes_be, args, 1, "failed to write to stdout");
  clearerr(stdout);
  check_failure(&interpreter, std_println_bytes, NULL, 0, "failed to write to stdout");
  clearerr(stdout);
  assert(dup2(saved, STDOUT_FILENO) >= 0);
  assert(close(saved) == 0);
  assert(interpreter.runtime_allocation_count == 0);
  return 0;
}
