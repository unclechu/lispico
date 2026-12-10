#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../../src/storage.h"
#include "../../src/parse.h"
#include "../../src/evaluate.h"
#include "../../src/stdlib-sleep.h"

static void configure_functions(EvalSettingsInterface *interface) {
  Interpreter *interpreter = interface->interpreter;
  const char *symbol_name;
  POPULATE_STDLIB_SLEEP();
  Symbol *nonfinite = interface->define_symbol(interface, "nonfinite", SYM_VARIABLE);
  if (nonfinite == NULL) return;
  nonfinite->as.variable = (Value) { .type = TYPE_F32, .as.f32 = INFINITY };
  Symbol *not_a_number = interface->define_symbol(interface, "not-a-number", SYM_VARIABLE);
  if (not_a_number == NULL) return;
  not_a_number->as.variable = (Value) { .type = TYPE_F32, .as.f32 = NAN };
  return;

  symbol_define_fail:
    interface->report_failure(interface, "Could not register host functions");
    return;
}

static EvalOutcome run_program(Interpreter *interpreter, const char *source) {
  char error[ERR_MSG_SIZE] = {'\0'};
  assert(parse_source(interpreter, source, strlen(source), &error));
  EvalOutcome outcome = evaluate(interpreter, configure_functions, NULL);
  assert(interpreter->gc_roots == NULL);
  assert(interpreter->function_call == NULL);
  return outcome;
}

static void check_failure(
  Interpreter *interpreter,
  const char *name,
  const char *arguments,
  const char *diagnostic
) {
  char source[256] = {'\0'};
  int written = snprintf(source, sizeof(source), "(%s%s)", name, arguments);
  assert(written > 0 && (size_t)written < sizeof(source));
  EvalOutcome outcome = run_program(interpreter, source);
  if (outcome.kind != EVAL_FAIL || strstr(outcome.as.fail_msg, diagnostic) == NULL)
    fprintf(stderr, "Unexpected outcome for %s: %s\n", source, outcome.as.fail_msg);
  assert(outcome.kind == EVAL_FAIL);
  char prefix[64] = {'\0'};
  snprintf(prefix, sizeof(prefix), "(%s)", name);
  assert(strncmp(outcome.as.fail_msg, prefix, strlen(prefix)) == 0);
  assert(strstr(outcome.as.fail_msg, diagnostic) != NULL);
  assert(outcome.failure_expression_index == 0);
}

static void check_success(Interpreter *interpreter, const char *source) {
  EvalOutcome outcome = run_program(interpreter, source);
  if (outcome.kind != EVAL_OK) fprintf(stderr, "%s: %s\n", source, outcome.as.fail_msg);
  assert(outcome.kind == EVAL_OK);
}

int main(void) {
  static Expression expressions[1024] = {0};
  static ExpressionAllocation expression_allocations[512] = {0};
  static Symbol symbols[512] = {0};
  static EvalRuntimeAllocation allocations[512] = {0};
  static uint32_t deferred_indices[64] = {0};
  InterpreterStorage storage = {
    .expressions = expressions,
    .expression_capacity = 1024,
    .expression_allocations = expression_allocations,
    .expression_allocation_capacity = 512,
    .symbols = symbols,
    .symbol_capacity = 512,
    .runtime_allocations = allocations,
    .runtime_allocation_capacity = 512,
    .deferred_expression_indices = deferred_indices,
    .deferred_expression_capacity = 64,
  };
  Interpreter interpreter = {0};
  assert(configure_interpreter_storage(&interpreter, &storage));

  // The byte constructor accepts only u32 values in the byte range.
  check_failure(&interpreter, "str-from-chars", " 65 256", "out of range");
  check_failure(&interpreter, "str-from-chars", " 4294967295", "out of range");
  check_failure(&interpreter, "str-from-chars", " 65 -1", "u32 bytes");
  check_failure(&interpreter, "str-from-chars", " 65 1.0", "u32 bytes");
  check_failure(&interpreter, "str-from-chars", " 65 \"x\"", "u32 bytes");

  // Modulo has its own binary implementation, unlike the variadic division
  // functions. Cover its zero-divisor checks and the signed remainder whose
  // corresponding quotient would overflow i32.
  check_failure(&interpreter, "mod", " 10 0", "division by zero");
  check_failure(&interpreter, "mod", " -10 (type i32 0)", "division by zero");
  check_failure(&interpreter, "mod", " 10.0 -0.0", "division by zero");
  check_failure(&interpreter, "mod", " 1 -1", "same type");
  check_failure(&interpreter, "mod", " \"a\" \"b\"", "unexpected type");
  check_success(&interpreter,
    "(assert (== (mod i32-min -1) (type i32 0))) "
    "(assert (== (type-of (mod i32-min -1)) i32)) "
    "(assert (== (mod i32-min (type i32 3)) -2)) "
    "(assert (== (mod -5 (type i32 3)) -2)) "
    "(assert (== (mod u32-max u32-max) 0))");

  const char *comparisons[] = {"<=", ">", ">="};
  for (size_t i = 0; i < sizeof(comparisons) / sizeof(*comparisons); ++i) {
    const char *name = comparisons[i];
    check_failure(&interpreter, name, "", "expects exactly 2 arguments");
    check_failure(&interpreter, name, " 1", "expects exactly 2 arguments");
    check_failure(&interpreter, name, " 1 2 3", "expects exactly 2 arguments");
    check_failure(&interpreter, name, " 1 -1", "same type");
    check_failure(&interpreter, name, " 1 \"1\"", "same type");
    check_failure(&interpreter, name, " (arr 1) (arr 2)", "expects two values");
    check_failure(&interpreter, name, " empty 1", "expects two values");
  }
  check_success(&interpreter,
    "(assert (<= u32-min u32-max)) (assert (<= u32-max u32-max)) "
    "(assert (> i32-max i32-min)) (assert (not (> i32-min i32-min))) "
    "(assert (>= -0.0 0.0)) (assert (not (>= -1.0 0.0))) "
    "(assert (> \"A\\0C\" \"A\\0B\")) (assert (<= \"\" \"a\")) "
    "(assert (>= \"abc\" \"ab\"))");

  const char *rounding[] = {"floor", "ceiling", "round", "trunc"};
  for (size_t i = 0; i < sizeof(rounding) / sizeof(*rounding); ++i) {
    const char *name = rounding[i];
    check_failure(&interpreter, name, "", "expects exactly 1 argument");
    check_failure(&interpreter, name, " 1 2", "expects exactly 1 argument");
    check_failure(&interpreter, name, " \"1\"", "unexpected type");
    check_failure(&interpreter, name, " (arr 1)", "numeric");
    check_failure(&interpreter, name, " empty", "numeric");
    char source[256] = {'\0'};
    int written = snprintf(source, sizeof(source),
      "(assert (== (%s u32-max) u32-max)) (assert (== (%s i32-min) i32-min)) "
      "(assert (== (type-of (%s 1.0)) f32))", name, name, name);
    assert(written > 0 && (size_t)written < sizeof(source));
    check_success(&interpreter, source);
  }
  check_success(&interpreter,
    "(assert (== (floor -1.5) -2.0)) (assert (== (ceiling -1.5) -1.0)) "
    "(assert (== (round -1.5) -2.0)) (assert (== (round 1.5) 2.0)) "
    "(assert (== (trunc -1.5) -1.0)) (assert (== (trunc 1.5) 1.0))");

  const char *sleep_functions[] = {"sleep-s", "sleep-ms", "sleep-us"};
  for (size_t i = 0; i < sizeof(sleep_functions) / sizeof(*sleep_functions); ++i) {
    const char *name = sleep_functions[i];
    check_failure(&interpreter, name, "", "expects exactly 1 argument");
    check_failure(&interpreter, name, " 0 0", "expects exactly 1 argument");
    check_failure(&interpreter, name, " -1", "non-negative, finite numeric duration");
    check_failure(&interpreter, name, " -0.5", "non-negative, finite numeric duration");
    check_failure(&interpreter, name, " \"0\"", "non-negative, finite numeric duration");
    check_failure(&interpreter, name, " (arr 0)", "non-negative, finite numeric duration");
    check_failure(&interpreter, name, " empty", "non-negative, finite numeric duration");
    check_failure(&interpreter, name, " nonfinite", "non-negative, finite numeric duration");
    check_failure(&interpreter, name, " not-a-number", "non-negative, finite numeric duration");
    check_failure(&interpreter, name, " f32-max", "non-negative, finite numeric duration");
    char source[128] = {'\0'};
    snprintf(source, sizeof(source), "42 (%s 0)", name);
    EvalOutcome outcome = run_program(&interpreter, source);
    assert(outcome.kind == EVAL_OK);
    assert(outcome.result.kind == SYM_VARIABLE);
    assert(outcome.result.as.value.type == TYPE_U32);
    assert(outcome.result.as.value.as.u32 == 42);
    snprintf(source, sizeof(source), "(%s 0.0) (%s (type i32 0))", name, name);
    check_success(&interpreter, source);
  }

  // Stream flushing (including arity rejection) is already exercised by
  // standard-streams.c in independent child processes.

  const char *predicates[] = {"is-immutable-ref", "has-immutable-refs"};
  for (size_t i = 0; i < sizeof(predicates) / sizeof(*predicates); ++i) {
    check_failure(&interpreter, predicates[i], "", "expects exactly 1 argument");
    check_failure(&interpreter, predicates[i], " 1 2", "expects exactly 1 argument");
  }
  // These predicates accept non-reference kinds and return false, rather than
  // rejecting them. Only the arity is restricted.
  check_success(&interpreter,
    "(assert (== (is-immutable-ref empty) false)) "
    "(assert (== (has-immutable-refs empty) false)) "
    "(assert (== (is-immutable-ref 1) false)) "
    "(assert (== (has-immutable-refs -1) false)) "
    "(assert (== (is-immutable-ref (arr 1)) false)) "
    "(assert (has-immutable-refs (immutable-ref (arr 1))))");

  // The diagnostic audit also found no operation-specific failure fixture
  // for concatenation or explicit conversion.
  check_failure(&interpreter, "str", " 1", "all arguments must be strings");
  check_failure(&interpreter, "str", " \"prefix\" 1", "all arguments must be strings");
  check_failure(&interpreter, "str", " (arr 1)", "all arguments must be strings");
  check_failure(&interpreter, "str", " empty", "all arguments must be strings");
  check_success(&interpreter,
    "(assert (== (str) \"\")) "
    "(assert (== (str \"A\\0\" \"B\") \"A\\0B\"))");
  check_failure(&interpreter, "type", "", "expects exactly 2 arguments");
  check_failure(&interpreter, "type", " u32", "expects exactly 2 arguments");
  check_failure(&interpreter, "type", " u32 1 2", "expects exactly 2 arguments");
  check_failure(&interpreter, "type", " \"u32\" 1", "expects a u32 type identifier");
  check_failure(&interpreter, "type", " u32 (arr 1)", "scalar value");
  check_failure(&interpreter, "type", " void 1", "unknown target type identifier");
  check_failure(&interpreter, "type", " u32 \"invalid\"", "invalid numeric string");
  check_failure(&interpreter, "type", " u32 -1", "range");
  check_failure(&interpreter, "type", " i32 u32-max", "range");
  check_failure(&interpreter, "type", " u32 \"4294967296\"", "range");
  check_success(&interpreter,
    "(assert (== (type u32 \"4294967295\") u32-max)) "
    "(assert (== (type i32 \"-2147483648\") i32-min))");

  clean_evaluation(&interpreter);
  clean_symbols(&interpreter);
  clean_expressions(&interpreter);
  puts("Standard library validation tests passed");
  return 0;
}
