#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../../src/storage.h"
#include "../../src/parse.h"
#include "../../src/evaluate.h"

static EvalOutcome run_program(
  Interpreter *interpreter,
  const char *source
) {
  char parse_error[ERR_MSG_SIZE] = {'\0'};
  if (!parse_source(interpreter, source, strlen(source), &parse_error)) {
    fprintf(stderr, "Parse failed: %s\n", parse_error);
    assert(false);
  }
  return evaluate(interpreter, NULL, NULL);
}

static void clean_program(Interpreter *interpreter) {
  clean_evaluation(interpreter);
  clean_symbols(interpreter);
  clean_expressions(interpreter);
}

static void check_boolean(
  Interpreter *interpreter,
  const char *source,
  uint32_t expected
) {
  EvalOutcome outcome = run_program(interpreter, source);
  if (outcome.kind != EVAL_OK) {
    fprintf(stderr, "Unexpected failure in %s: %s\n", source, outcome.as.fail_msg);
  }
  assert(outcome.kind == EVAL_OK);
  assert(outcome.result.kind == SYM_VARIABLE);
  assert(outcome.result.as.value.type == TYPE_U32);
  assert(outcome.result.as.value.as.u32 == expected);
  clean_program(interpreter);
}

static void check_failure(
  Interpreter *interpreter,
  const char *source,
  const char *expected_error
) {
  EvalOutcome outcome = run_program(interpreter, source);
  assert(outcome.kind == EVAL_FAIL);
  if (strstr(outcome.as.fail_msg, expected_error) == NULL) {
    fprintf(stderr, "Unexpected failure in %s: %s\n", source, outcome.as.fail_msg);
  }
  assert(strstr(outcome.as.fail_msg, expected_error) != NULL);
  clean_program(interpreter);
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

  check_boolean(&interpreter, "(not 0)", 1);
  check_boolean(&interpreter, "(not 12)", 0);
  check_boolean(&interpreter, "(not -5)", 0);
  check_boolean(&interpreter, "(not 0.0)", 1);
  check_boolean(&interpreter, "(not 0.1)", 0);
  check_boolean(&interpreter, "(not (not -7))", 1);
  check_boolean(&interpreter, "(call \"not\" 0)", 1);
  check_boolean(&interpreter, "(apply \"not\" (arr 1))", 0);

  check_boolean(&interpreter, "(xor)", 0);
  check_boolean(&interpreter, "(xor 0)", 0);
  check_boolean(&interpreter, "(xor 12)", 1);
  check_boolean(&interpreter, "(xor 12 21)", 0);
  check_boolean(&interpreter, "(xor 12 0)", 1);
  check_boolean(&interpreter, "(xor -12 21)", 0);
  check_boolean(&interpreter, "(xor 0.0 -0.5)", 1);
  check_boolean(&interpreter, "(xor 12 -21 0.5)", 1);
  check_boolean(&interpreter, "(xor 1 1 1 1)", 0);
  check_boolean(&interpreter, "(xor 1 1 1 1 1)", 1);
  check_boolean(&interpreter, "(call \"xor\" 12 21)", 0);
  check_boolean(&interpreter, "(apply \"xor\" 12 (arr 0 0 5))", 0);
  check_boolean(&interpreter, "(apply \"xor\" (arr 0 1 0))", 1);
  check_boolean(&interpreter, "(apply \"xor\" (arr-new \"empty-tail\" u32 0))", 0);

  // Native argument evaluation is eager; each operand is evaluated once.
  check_boolean(
    &interpreter,
    "(var \"count\" 0) "
    "(assert (== (xor true (set \"count\" (+ count 1)) false) false)) "
    "count",
    1
  );
  check_boolean(
    &interpreter,
    "(var \"count\" 0) "
    "(assert (== (not (set \"count\" (+ count 1))) false)) "
    "count",
    1
  );

  check_failure(&interpreter, "(not)", "(not) expects exactly 1 argument");
  check_failure(&interpreter, "(not 1 0)", "(not) expects exactly 1 argument");
  check_failure(&interpreter, "(not \"hello\")", "(not) condition must be a numeric value");
  check_failure(&interpreter, "(not (arr 1 2))", "(not) condition must be a numeric value");
  check_failure(&interpreter, "(not empty)", "(not) condition must be a numeric value");
  check_failure(&interpreter, "(xor \"hello\")", "(xor) condition must be a numeric value");
  check_failure(&interpreter, "(xor 12 \"hello\")", "(xor) condition must be a numeric value");
  check_failure(&interpreter, "(xor (arr 1 2))", "(xor) condition must be a numeric value");
  check_failure(&interpreter, "(xor empty)", "(xor) condition must be a numeric value");
  check_failure(&interpreter, "(xor true (fail \"reached\"))", "(fail) evaluation failed: reached");

  puts("Boolean native function tests passed");
  return 0;
}
