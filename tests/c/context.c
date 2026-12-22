#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../../src/storage.h"
#include "../../src/parse.h"
#include "../../src/evaluate.h"

static EvalOutcome run_program(
  Interpreter *interpreter,
  const char *source,
  EvalOutcomeKind expected_kind
) {
  char parse_error[ERR_MSG_SIZE] = {'\0'};
  assert(parse_source(interpreter, source, strlen(source), &parse_error));

  EvalOutcome outcome = evaluate(interpreter, NULL, NULL);
  if (outcome.kind != expected_kind && outcome.kind == EVAL_FAIL)
    fprintf(stderr, "Evaluation failed: %s\n", outcome.as.fail_msg);
  assert(outcome.kind == expected_kind);

  // Every context frame must unwind through returns, exits, jumps and failure.
  assert(interpreter->context_frame == NULL);
  assert(interpreter->gc_roots == NULL);
  assert(interpreter->local_scope == NULL);
  assert(interpreter->active_local_scope == NULL);
  assert(interpreter->function_call == NULL);
  assert(interpreter->current_sequence_depth == 0);
  assert(interpreter->pending_leave_count == 0);
  assert(interpreter->pending_jump_index == EXPR_NONE);

  return outcome;
}

static void finish_program(Interpreter *interpreter) {
  clean_evaluation(interpreter);
  clean_symbols(interpreter);
  clean_expressions(interpreter);
  assert(interpreter->context_frame == NULL);
}

static void expect_number(
  Interpreter *interpreter,
  const char *source,
  uint32_t expected
) {
  EvalOutcome outcome = run_program(interpreter, source, EVAL_OK);
  assert(outcome.result.kind == SYM_VARIABLE);
  assert(outcome.result.as.value.type == TYPE_U32);
  assert(outcome.result.as.value.as.u32 == expected);
  finish_program(interpreter);
}

static void expect_failure(
  Interpreter *interpreter,
  const char *source,
  const char *message
) {
  EvalOutcome outcome = run_program(interpreter, source, EVAL_FAIL);
  assert(strstr(outcome.as.fail_msg, message) != NULL);
  finish_program(interpreter);
}

int main(void) {
  static Expression expressions[2048] = {0};
  static ExpressionAllocation expression_allocations[2048] = {0};
  static Symbol symbols[512] = {0};
  static EvalRuntimeAllocation runtime_allocations[512] = {0};
  static uint32_t deferred_indices[128] = {0};

  InterpreterStorage storage = {
    .expressions = expressions,
    .expression_capacity = 2048,
    .expression_allocations = expression_allocations,
    .expression_allocation_capacity = 2048,
    .symbols = symbols,
    .symbol_capacity = 512,
    .runtime_allocations = runtime_allocations,
    .runtime_allocation_capacity = 512,
    .deferred_expression_indices = deferred_indices,
    .deferred_expression_capacity = 128,
  };
  Interpreter interpreter = {0};
  assert(configure_interpreter_storage(&interpreter, &storage));

  // An empty series has no final expression to supply a value.
  EvalOutcome empty_series = run_program(&interpreter, "(series)", EVAL_OK);
  assert(empty_series.result.kind == SYM_EMPTY);
  finish_program(&interpreter);

  // The first step inherits the previous result. Later steps replace it
  // without shadowing the value installed by the surrounding context.
  expect_number(
    &interpreter,
    "(with-context 10 5 (series (+ (last-val) 2) (* (last-val) (get-context))))",
    70
  );

  // A series cannot provide the missing scope at top level.
  expect_failure(&interpreter, "(series (local \"n\" 1))", "requires an active (do)");
  expect_failure(&interpreter, "(series (defer 1))", "requires an active (do)");

  // Only the function and iteration contribute to the depth. The loop
  // consumes the break and the function sees its value through the series.
  expect_number(
    &interpreter,
    "(fn \"level\" (series (repeat (series (break 1 (depth)))))) "
    "(level)",
    2
  );

  // A leave crosses both series before the enclosing scope consumes it.
  expect_number(
    &interpreter,
    "(do (series (series (leave 1 42))) (fail \"missed leave\"))",
    42
  );

  // Jump back into an inactive branch. Rechecking the condition or
  // replaying the prefix would change the count and fail the test.
  expect_number(
    &interpreter,
    "(var \"n\" 0) "
    "(if (== n 0) (series "
    "  (set \"n\" 10) "
    "  (do (series (label \"again\") (set \"n\" (+ n 1)))))) "
    "(if (== n 11) (series (set \"n\" 20) (goto again))) "
    "(+ n 0)",
    21
  );

  // The final body expression supplies the result of `(with-context)`.
  expect_number(
    &interpreter,
    "(with-context 1 2 3)",
    3
  );

  // Even a single body expression can read the initial value.
  expect_number(
    &interpreter,
    "(with-context 42 (last-val))",
    42
  );

  // Each step updates `(last-val)`. The final addition uses the original
  // context, so the result is ((123 + 10) * 2) + 123.
  expect_number(
    &interpreter,
    "(with-context 123 "
    "  (+ (last-val) 10) "
    "  (* (last-val) 2) "
    "  (+ (last-val) (get-context)))",
    ((123 + 10) * 2) + 123
  );

  // The inner result becomes the next `(last-val)`, but `(get-context)`
  // must already refer to the outer value when the addition runs.
  expect_number(
    &interpreter,
    "(with-context 5 "
    "  (with-context 6 "
    "    (+ (last-val) 1) "
    "    (* (last-val) 2)) "
    "  (+ (last-val) (get-context)))",
    ((6 + 1) * 2) + 5
  );

  // The deferred assignment runs when the enclosing `(do)` ends. It must
  // see the update to “n” made after the context has been restored.
  expect_number(
    &interpreter,
    "(var \"seen\" 0) "
    "(do "
    "  (with-context 4 "
    "    (local \"n\" (last-val)) "
    "    (defer (set \"seen\" n))) "
    "  (assert (== seen 0)) "
    "  (set \"n\" 8)) "
    "seen",
    8
  );

  expect_number(
    &interpreter,
    "(with-context 123 (+ (get-context) (with-context 321 (+ (get-context) 10))))",
    454
  );
  expect_number(
    &interpreter,
    "(with-context 7 (+ (get-context) (with-context (+ (get-context) 1) "
    " (get-context)) (get-context)))",
    22
  );
  expect_number(
    &interpreter,
    "(fn \"reader\" (get-context)) "
    "(fn \"inner\" (with-context 100 (reader))) "
    "(with-context 11 (+ (reader) (inner) (reader)))",
    122
  );
  expect_number(
    &interpreter,
    "(macro \"duplicate\" (args \"v\") "
    "(with-context v (+ (get-context) (get-context)))) "
    "(expand-macro \"duplicate\" 10)",
    20
  );

  // Both readers see the same increment. Evaluating the initializer again
  // would also change the counter returned by the program.
  expect_number(
    &interpreter,
    "(var \"counter\" 0) "
    "(with-context (set \"counter\" (+ counter 1)) "
    "  (assert (== (last-val) 1)) "
    "  (assert (== (get-context) 1))) "
    "counter",
    1
  );

  // Interrupt each body after its first expression. The explicit failures
  // catch any attempt to continue evaluating after a control transfer.
  expect_number(
    &interpreter,
    "(fn \"early\" "
    "  (with-context 17 "
    "    (+ (last-val) 1) "
    "    (return (get-context)) "
    "    (fail \"continued after return\"))) "
    "(early)",
    17
  );

  // Leaving one scope must exit the surrounding `(do)`.
  expect_number(
    &interpreter,
    "(do "
    "  (with-context 13 "
    "    (+ (last-val) 1) "
    "    (leave 1 (get-context)) "
    "    (fail \"continued after leave\")) "
    "  (fail \"unexpected scope\"))",
    13
  );

  // Jump back only on the first pass. The second pass completes normally.
  expect_number(
    &interpreter,
    "(var \"counter\" 0) "
    "(do "
    "  (label \"retry\") "
    "  (set \"counter\" (+ counter 1)) "
    "  (if (== counter 1) "
    "    (with-context counter "
    "      (get-context) "
    "      (goto retry) "
    "      (fail \"continued after goto\")))) "
    "counter",
    2
  );

  // A successful exit carries the context value out of the evaluator.
  EvalOutcome exit_outcome = run_program(
    &interpreter,
    "(with-context 12 "
    "  (+ (last-val) 1) "
    "  (exit 0 (get-context)) "
    "  (fail \"continued after exit\"))",
    EVAL_EXIT
  );
  assert(exit_outcome.as.exit_code == 0);
  assert(exit_outcome.result.kind == SYM_VARIABLE);
  assert(exit_outcome.result.as.value.as.u32 == 12);
  finish_program(&interpreter);

  // Replace the last result with the string’s size before collecting garbage.
  // The context alone must keep the original string alive without copying it.
  EvalOutcome string_result = run_program(
    &interpreter,
    "(with-context (str \"hello\") "
    "  (str-size (last-val)) "
    "  (gc) "
    "  (get-context))",
    EVAL_OK
  );
  assert(string_result.result.kind == SYM_VARIABLE);
  assert(string_result.result.as.value.type == TYPE_STRING);
  assert(interpreter.runtime_allocation_count == 1);
  assert(
    string_result.result.as.value.as.string.base ==
    interpreter.storage.runtime_allocations[0].data
  );
  finish_program(&interpreter);

  // Same guarantee for the descriptor backing of an anonymous array.
  EvalOutcome array_result = run_program(
    &interpreter,
    "(with-context (arr 10 20) (get-context))",
    EVAL_OK
  );
  assert(array_result.result.kind == SYM_ARRAY);
  assert(interpreter.runtime_allocation_count == 1);
  assert(array_result.result.as.array.base == interpreter.storage.runtime_allocations[0].data);
  assert(((uint32_t*)array_result.result.as.array.data)[1] == 20);
  finish_program(&interpreter);

  // An otherwise unreachable context remains a GC root through the body,
  // including when it holds strings nested inside an array.
  EvalOutcome retained_result = run_program(
    &interpreter,
    "(with-context (arr (str \"A\") (str \"B\")) "
    " (do (gc) (arr-get (get-context) 1)))",
    EVAL_OK
  );
  assert(retained_result.result.kind == SYM_VARIABLE);
  assert(retained_result.result.as.value.type == TYPE_STRING);
  assert(retained_result.result.as.value.as.string.length == 1);
  assert(retained_result.result.as.value.as.string.data[0] == 'B');
  finish_program(&interpreter);

  expect_failure(&interpreter, "(get-context)", "requires an active (with-context)");
  expect_failure(&interpreter, "(with-context 1)", "expects at least 2 arguments");
  expect_failure(&interpreter, "(with-context 1 (get-context 1))", "does not take any arguments");
  expect_failure(&interpreter, "(with-context (fail \"value failed\") 1)", "value failed");

  // A later expression must never mask the first failure.
  expect_failure(
    &interpreter,
    "(with-context 1 "
    "  (get-context) "
    "  (fail \"body failed\") "
    "  (fail \"continued after failure\"))",
    "body failed"
  );

  expect_failure(
    &interpreter,
    "(with-context 2 (with-context (fail \"inner failed\") (get-context)))",
    "inner failed"
  );

  // The evaluator can be reused after a failure; stale contexts cannot leak.
  expect_failure(&interpreter, "(get-context)", "requires an active (with-context)");
  expect_number(&interpreter, "(with-context 2 (get-context))", 2);

  puts("Context evaluation tests passed");
  return 0;
}
