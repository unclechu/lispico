#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../../src/storage.h"
#include "../../src/parse.h"
#include "../../src/evaluate.h"
#include "../../src/stdlib-variables.h"

static void check_program(
  Interpreter *interpreter,
  const char *source,
  EvalOutcomeKind expected_kind,
  const char *expected_error
) {
  char error[ERR_MSG_SIZE] = {'\0'};
  assert(parse_source(interpreter, source, strlen(source), &error));

  EvalOutcome outcome = evaluate(interpreter, NULL, NULL);
  assert(outcome.kind == expected_kind);
  if (expected_error != NULL) {
    assert(outcome.kind == EVAL_FAIL);
    assert(strcmp(outcome.as.fail_msg, expected_error) == 0);
  }
  assert(interpreter->local_scope == NULL);
  assert(interpreter->active_local_scope == NULL);
  assert(interpreter->function_call == NULL);

  clean_evaluation(interpreter);
  clean_symbols(interpreter);
  clean_expressions(interpreter);
}

int main(void) {
  static Expression expressions[2048] = {0};
  static ExpressionAllocation expression_allocations[1024] = {0};
  static Symbol symbols[512] = {0};
  static EvalRuntimeAllocation runtime_allocations[1024] = {0};
  static uint32_t deferred_indices[64] = {0};

  InterpreterStorage storage = {
    .expressions = expressions,
    .expression_capacity = 2048,
    .expression_allocations = expression_allocations,
    .expression_allocation_capacity = 1024,
    .symbols = symbols,
    .symbol_capacity = 512,
    .runtime_allocations = runtime_allocations,
    .runtime_allocation_capacity = 1024,
    .deferred_expression_indices = deferred_indices,
    .deferred_expression_capacity = 64,
  };
  Interpreter interpreter = {0};
  assert(configure_interpreter_storage(&interpreter, &storage));

  // An immutable glyph reference is rebound without copying its string bytes.
  Symbol *glyph = symbol_define(&interpreter, "glyph", SYM_VARIABLE);
  assert(glyph != NULL);
  const char *initial = " ";
  const char *replacement = "╔";
  glyph->as.variable = (Value) {
    .type = TYPE_STRING,
    .as.string = {
      .data = initial, .base = initial, .length = strlen(initial),
      .immutable_ref = true, .nul_terminated = true,
    },
  };
  const char *name = "glyph";
  Datum args[2] = {
    {
      .kind = SYM_VARIABLE,
      .as.value = {
        .type = TYPE_STRING,
        .as.string = {
          .data = name, .base = name, .length = strlen(name),
          .immutable_ref = true, .nul_terminated = true,
        },
      },
    },
    {
      .kind = SYM_VARIABLE,
      .as.value = {
        .type = TYPE_STRING,
        .as.string = {
          .data = replacement, .base = replacement, .length = strlen(replacement),
          .immutable_ref = true, .nul_terminated = true,
        },
      },
    },
  };
  Datum result = std_rebind(&interpreter, args, 2);
  assert(result.kind == SYM_VARIABLE);
  assert(result.as.value.as.string.data == replacement);
  assert(glyph->as.variable.as.string.data == replacement);
  assert(glyph->as.variable.as.string.immutable_ref);
  assert(interpreter.runtime_allocation_count == 0);

  // Immutable arrays likewise reuse their backing storage without copying.
  Symbol *items = symbol_define(&interpreter, "items", SYM_ARRAY);
  assert(items != NULL);
  uint32_t first[] = {1, 2};
  uint32_t second[] = {3, 4, 5};
  items->as.array = (Array) {
    .element_type = TYPE_U32, .length = 2,
    .data = first, .base = first, .immutable_ref = true,
  };
  const char *array_name = "items";
  args[0].as.value.as.string = (String) {
    .data = array_name, .base = array_name, .length = strlen(array_name),
    .immutable_ref = true, .nul_terminated = true,
  };
  args[1] = (Datum) {
    .kind = SYM_ARRAY,
    .as.array = {
      .element_type = TYPE_U32, .length = 3,
      .data = second, .base = second, .immutable_ref = true,
    },
  };
  result = std_rebind(&interpreter, args, 2);
  assert(result.kind == SYM_ARRAY);
  assert(result.as.array.data == second);
  assert(items->as.array.data == second);
  assert(items->as.array.immutable_ref);
  assert(interpreter.runtime_allocation_count == 0);
  clean_evaluation(&interpreter);
  clean_symbols(&interpreter);

  // Locals shadow globals. In an inner scope, rebind an outer local until a
  // nearer local is defined. The global symbol is never changed.
  check_program(
    &interpreter,
    "(var \"v\" 100) "
    "(do (local \"v\" 1) "
    "  (do (assert (== (rebind \"v\" 2) 2)) "
    "    (assert (== v 2)) "
    "    (local \"v\" 3) "
    "    (rebind \"v\" (immutable-ref \"foo\")) "
    "    (assert (== v \"foo\")) "
    "    (assert (is-immutable-ref v))) "
    "  (assert (== v 2))) "
    "(assert (== v 100)) "
    "(rebind \"v\" -7) "
    "(assert (== v -7))",
    EVAL_OK,
    NULL
  );

  // Changing the destination kind, copying mutable buffers, and rebinding
  // a reset TYPE_VOID variable use the same semantics as (override).
  check_program(
    &interpreter,
    "(var \"source\" (arr \"one\" \"two\")) "
    "(do (local \"v\" 1) "
    "  (rebind \"v\" source) "
    "  (arr-set \"source\" 0 \"modified\") "
    "  (assert (== (arr-get v 0) \"one\")) "
    "  (rebind \"v\" v) "
    "  (assert (== (arr-get v 1) \"two\")) "
    "  (reset \"v\") "
    "  (rebind \"v\" (immutable-ref \"◆\")) "
    "  (assert (is-immutable-ref v)) "
    "  (assert (== v \"◆\")))",
    EVAL_OK,
    NULL
  );

  // Functions can rebind their own locals and globals, but not a local in
  // the calling function’s scope.
  check_program(
    &interpreter,
    "(var \"v\" 1) "
    "(fn \"work\" (do (local \"local-v\" 2) "
    "  (rebind \"local-v\" 3) "
    "  (assert (== local-v 3)) "
    "  (rebind \"v\" 4))) "
    "(do (local \"v\" 99) (work) (assert (== v 99))) "
    "(assert (== v 4))",
    EVAL_OK,
    NULL
  );
  check_program(
    &interpreter,
    "(fn \"work\" (rebind \"caller-local\" 2)) "
    "(do (local \"caller-local\" 1) (work))",
    EVAL_FAIL,
    "(rebind) symbol “caller-local” is not defined"
  );

  // Scoped rebinding cannot overwrite label or native-function symbols.
  check_program(
    &interpreter,
    "(label \"here\") (rebind \"here\" 9)",
    EVAL_FAIL,
    "(rebind) symbol “here” is not a variable or array"
  );
  check_program(
    &interpreter,
    "(rebind \"str\" 9)",
    EVAL_FAIL,
    "(rebind) symbol “str” is not a variable or array"
  );
  check_program(
    &interpreter,
    "(do (local \"x\" 2) (freeze (var-ref \"x\")) (rebind \"x\" 3))",
    EVAL_FAIL,
    "(rebind) symbol “_LOCAL_0_x” is frozen"
  );

  // The original global-only override behavior is unchanged.
  check_program(
    &interpreter,
    "(var \"x\" 5) "
    "(do (local \"x\" 10) (override \"x\" 6) (assert (== x 10))) "
    "(assert (== x 6))",
    EVAL_OK,
    NULL
  );

  puts("Scoped rebind tests passed");
  return 0;
}
