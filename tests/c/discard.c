#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../../src/storage.h"
#include "../../src/parse.h"
#include "../../src/evaluate.h"

static void check_discard(
  Interpreter *interpreter,
  const char *source,
  EvalOutcomeKind expected_kind,
  SymbolKind expected_result_kind,
  const char *expected_failure
) {
  char parse_error[ERR_MSG_SIZE] = {'\0'};
  assert(parse_source(interpreter, source, strlen(source), &parse_error));

  EvalOutcome outcome = evaluate(interpreter, NULL, NULL);
  assert(outcome.kind == expected_kind);

  if (outcome.kind == EVAL_OK) {
    assert(outcome.result.kind == expected_result_kind);
  } else {
    assert(expected_failure != NULL);
    assert(strstr(outcome.as.fail_msg, expected_failure) != NULL);
  }

  clean_evaluation(interpreter);
  clean_symbols(interpreter);
  clean_expressions(interpreter);
}

int main(void) {
  static Expression expressions[512] = {0};
  static ExpressionAllocation expression_allocations[256] = {0};
  static Symbol symbols[512] = {0};
  static EvalRuntimeAllocation runtime_allocations[256] = {0};
  static uint32_t deferred_indices[64] = {0};

  InterpreterStorage storage = {
    .expressions = expressions,
    .expression_capacity = 512,
    .expression_allocations = expression_allocations,
    .expression_allocation_capacity = 256,
    .symbols = symbols,
    .symbol_capacity = 512,
    .runtime_allocations = runtime_allocations,
    .runtime_allocation_capacity = 256,
    .deferred_expression_indices = deferred_indices,
    .deferred_expression_capacity = 64,
  };
  Interpreter interpreter = {0};
  assert(configure_interpreter_storage(&interpreter, &storage));

  check_discard(&interpreter, "(discard 42)", EVAL_OK, SYM_EMPTY, NULL);
  check_discard(&interpreter, "(discard empty)", EVAL_OK, SYM_EMPTY, NULL);
  check_discard(&interpreter, "(discard \"text\")", EVAL_OK, SYM_EMPTY, NULL);
  check_discard(&interpreter, "(discard (arr 1 2))", EVAL_OK, SYM_EMPTY, NULL);
  check_discard(
    &interpreter,
    "(var \"n\" 0) (discard (set \"n\" (+ n 1))) n",
    EVAL_OK, SYM_VARIABLE, NULL
  );
  check_discard(
    &interpreter,
    "(var \"n\" 0) (discard (set \"n\" (+ n 1))) (assert (== n 1)) (discard 42)",
    EVAL_OK, SYM_EMPTY, NULL
  );
  check_discard(
    &interpreter,
    "(call \"discard\" 42)",
    EVAL_OK, SYM_EMPTY, NULL
  );
  check_discard(
    &interpreter,
    "(apply \"discard\" (arr 42))",
    EVAL_OK, SYM_EMPTY, NULL
  );
  check_discard(
    &interpreter,
    "(fn \"returned\" (discard (return 91))) "
    "(assert (== (returned) 91)) (discard 42)",
    EVAL_OK, SYM_EMPTY, NULL
  );
  check_discard(
    &interpreter,
    "(discard (fail \"inner failure\"))",
    EVAL_FAIL, SYM_EMPTY, "(fail) evaluation failed: inner failure"
  );
  check_discard(
    &interpreter,
    "(discard undefined)",
    EVAL_FAIL, SYM_EMPTY, "Undefined variable"
  );
  check_discard(
    &interpreter,
    "(discard)",
    EVAL_FAIL, SYM_EMPTY, "(discard) expects exactly 1 argument"
  );
  check_discard(
    &interpreter,
    "(discard 1 2)",
    EVAL_FAIL, SYM_EMPTY, "(discard) expects exactly 1 argument"
  );

  puts("Discard tests passed");
  return 0;
}
