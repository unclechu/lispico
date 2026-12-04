#define _POSIX_C_SOURCE 200809L

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../../src/evaluate.h"
#include "../../src/parse.h"
#include "../../src/source-registry.h"
#include "../../src/storage.h"

static void check_result(
  Interpreter *interpreter,
  const char *source,
  const ParseTimeDefinition *definitions,
  uint32_t expected,
  size_t instruction_count
) {
  ProgramMetadata metadata = {0};
  char error[ERR_MSG_SIZE] = {'\0'};
  bool parsed = parse_source_with_definitions(
    interpreter, source, strlen(source), definitions, &metadata, &error
  );
  if (!parsed) fprintf(stderr, "Parse failed: %s\nSource: %s\n", error, source);
  assert(parsed);
  assert(metadata.instructions_count == instruction_count);
  if (instruction_count > 0) {
    assert(metadata.instructions != NULL);
    assert(metadata.instructions_tail != NULL);
    assert(
      metadata.instructions->has_source_location ==
      (interpreter->storage.expression_source_locations != NULL)
    );
  }
  EvalOutcome outcome = evaluate(interpreter, NULL, NULL);
  assert(outcome.kind == EVAL_OK);
  assert(outcome.result.kind == SYM_VARIABLE);
  assert(outcome.result.as.value.type == TYPE_U32);
  assert(outcome.result.as.value.as.u32 == expected);
  clean_evaluation(interpreter);
  clean_symbols(interpreter);
  clean_expressions(interpreter);
  free_program_metadata(&metadata);
}

static void check_failure(
  Interpreter *interpreter,
  const char *source,
  const ParseTimeDefinition *definitions,
  const char *expected_error
) {
  ProgramMetadata metadata = {0};
  char error[ERR_MSG_SIZE] = {'\0'};
  assert(!parse_source_with_definitions(
    interpreter, source, strlen(source), definitions, &metadata, &error
  ));
  assert(strstr(error, expected_error) != NULL);
  assert(metadata.instructions_count == 0);
  assert(interpreter->expression_count == 0);
  free_program_metadata(&metadata);
}

static void write_file(const char *path, const char *source) {
  FILE *file = fopen(path, "wb");
  assert(file != NULL);
  size_t length = strlen(source);
  assert(fwrite(source, 1, length, file) == length);
  assert(fclose(file) == 0);
}

int main(void) {
  static Expression expressions[2048] = {0};
  static ExpressionSourceLocation locations[2048] = {0};
  static ExpressionAllocation allocations[2048] = {0};
  static Symbol symbols[512] = {0};
  static EvalRuntimeAllocation runtime[512] = {0};
  static uint32_t deferred[64] = {0};
  InterpreterStorage storage = {
    .expressions = expressions,
    .expression_capacity = 2048,
    .expression_source_locations = locations,
    .expression_source_location_capacity = 2048,
    .expression_allocations = allocations,
    .expression_allocation_capacity = 2048,
    .symbols = symbols,
    .symbol_capacity = 512,
    .runtime_allocations = runtime,
    .runtime_allocation_capacity = 512,
    .deferred_expression_indices = deferred,
    .deferred_expression_capacity = 64,
  };
  Interpreter interpreter = {0};
  assert(configure_interpreter_storage(&interpreter, &storage));

  ParseTimeDefinition absent = { .name = "ABSENT" };
  ParseTimeDefinition enabled = { .name = "ENABLED", .next = &absent };
  const char *numeric =
    "(+ 10 (when-defined \"ENABLED\" 20 30) "
    "(when-not-defined \"ENABLED\" 400) 1)";
  check_result(&interpreter, numeric, &enabled, 61, 0);
  check_result(&interpreter, numeric, NULL, 411, 0);

  // Source definitions are presence-only, encounter-ordered, and shared
  // with the host list without mutating it. Nested conditions see additions
  // made by earlier siblings even inside one ordinary expression.
  const char *defined =
    "(define \"ENABLED\") (define \"ENABLED\") "
    "(when-not-defined \"LOCAL\" (define \"LOCAL\")) "
    "(+ 10 (when-defined \"LOCAL\" (define \"BAR\") "
    "  (when-defined \"BAR\" 32)) "
    "  (when-not-defined \"ENABLED\" 100))";
  check_result(&interpreter, defined, &enabled, 42, 0);
  check_result(&interpreter, defined, NULL, 42, 0);
  assert(enabled.next == &absent && absent.next == NULL);
  assert(strcmp(enabled.name, "ENABLED") == 0);
  check_result(&interpreter,
    "(when-defined \"BAR\" 100) (when-not-defined \"BAR\" 42)", NULL, 42, 0);
  check_result(&interpreter,
    "(when-defined \"MISSING\" (define \"LEAK\") (define)) "
    "(when-not-defined \"LEAK\" 42)", NULL, 42, 0);
  check_result(&interpreter,
    "(when-defined \"LATER\" 100) (define \"LATER\") (when-defined \"LATER\" 42)",
    NULL, 42, 0);
  check_result(&interpreter,
    "(macro \"choose\" (args) (when-defined \"AFTER\" 42) "
    "  (when-not-defined \"AFTER\" 100)) "
    "(macro \"enable\" (args \"flag\") (define flag)) "
    "(expand-macro \"enable\" \"AFTER\") (expand-macro \"choose\")", NULL, 42, 0);
  check_result(&interpreter,
    "(macro \"delayed\" (args) (define \"NOT_YET\")) "
    "(when-not-defined \"NOT_YET\" 42)", NULL, 42, 0);
  check_failure(&interpreter, "(define)", NULL, "exactly one literal string");
  check_failure(&interpreter, "(define NAME)", NULL, "exactly one literal string");
  check_failure(&interpreter, "(define 42)", NULL, "exactly one literal string");
  check_failure(&interpreter, "(define \"A\" \"B\")", NULL, "exactly one literal string");
  check_failure(&interpreter, "(define \"\")", NULL, "nonempty");
  check_failure(&interpreter, "(define \"A\\0B\")", NULL, "null bytes");
  check_failure(&interpreter, "(define \"-A\")", NULL, "dash");
  check_failure(&interpreter, "(define \"A=B\")", NULL, "do not accept values");
  check_failure(&interpreter, "(define \"FAILED\") (define)", NULL, "literal string");
  check_result(&interpreter, "(when-not-defined \"FAILED\" 42)", NULL, 42, 0);

  // With no matching body, no expression nodes are allocated at all.
  const char *empty =
    "(define \"SOURCE_ONLY\") (define \"SOURCE_ONLY\") "
    "(when-not-defined \"ENABLED\") "
    "(when-defined \"UNKNOWN\" (instruction \"unused\"))";
  ProgramMetadata empty_metadata = {0};
  char empty_error[ERR_MSG_SIZE] = {'\0'};
  assert(parse_source_with_definitions(
    &interpreter, empty, strlen(empty), &enabled, &empty_metadata, &empty_error
  ));
  assert(interpreter.expression_count == 0);
  assert(interpreter.expression_allocation_count == 0);
  assert(empty_metadata.instructions_count == 0);
  free_program_metadata(&empty_metadata);
  clean_expressions(&interpreter);

  // The legacy parser API behaves as if no compile-time flags were defined.
  char error[ERR_MSG_SIZE] = {'\0'};
  assert(parse_source(&interpreter, numeric, strlen(numeric), &error));
  EvalOutcome legacy = evaluate(&interpreter, NULL, NULL);
  assert(legacy.kind == EVAL_OK);
  assert(legacy.result.as.value.as.u32 == 411);
  clean_evaluation(&interpreter);
  clean_symbols(&interpreter);
  clean_expressions(&interpreter);

  // Nested conditions contribute siblings, not an implicit (do) expression.
  const char *nested =
    "(+ 1 (when-defined \"ENABLED\" "
    "(when-not-defined \"MISSING\" 2 3) "
    "(when-defined \"ABSENT\" 4)) 5)";
  check_result(&interpreter, nested, &enabled, 15, 0);
  check_result(&interpreter, nested, NULL, 6, 0);
  check_result(
    &interpreter,
    "(+ 1 (when-defined \"ENABLED\" (when-not-defined \"ENABLED\" 123)) 2)",
    &enabled, 3, 0
  );

  // Disabled bodies are never parsed: invalid expressions, unavailable
  // includes, instructions, and future macros must have no side effects.
  const char *skipped =
    "(when-not-defined \"ENABLED\" "
    "  (include \"this-file-does-not-exist.lisp\") "
    "  (instruction \"discarded\" 1) "
    "  (macro \"future\" (args) (+ 1 2)) "
    "  (expand-macro \"future\") "
    "  (invalid parse-time expression (no such symbol))) "
    "(when-defined \"ENABLED\" "
    "  (instruction \"retained\" 3) "
    "  (instruction \"also-retained\") "
    "  (+ 4 5))";
  check_result(&interpreter, skipped, &enabled, 9, 2);

  // Strings, escaped quotes, line comments, nested block comments, and
  // parentheses inside discarded strings do not affect balancing.
  const char *lexical =
    "(when-not-defined \"ENABLED\" "
    "  \"(\\\")\" "
    "  ; ) ignored in a line comment\n"
    "  #| ( outer #| ) inner |# still comment ) |# "
    "  (println \"never evaluated\")) "
    "(when-defined \"ENABLED\" 42)";
  check_result(&interpreter, lexical, &enabled, 42, 0);

  // A selected condition can contain a parser-owned include-once
  // instruction without adding an enclosing runtime scope.
  char directory[] = "/tmp/lispico-conditions-XXXXXX";
  assert(mkdtemp(directory) != NULL);
  char main_path[512] = {'\0'};
  char child_path[512] = {'\0'};
  snprintf(main_path, sizeof(main_path), "%s/main.lisp", directory);
  snprintf(child_path, sizeof(child_path), "%s/child.lisp", directory);
  write_file(child_path,
    "(when-defined \"ROOT_FLAG\" (define \"CHILD_FLAG\"))\n"
    "(when-defined \"ENABLED\" (instruction \"include-once\"))\n"
    "(when-defined \"ENABLED\" (instruction \"from-child\"))\n"
    "(when-not-defined \"ENABLED\" (instruction \"from-disabled\"))\n"
    "(when-defined \"ENABLED\" 17)\n"
  );
  const char *root_source =
    "(define \"ROOT_FLAG\") "
    "(when-defined \"ENABLED\" (include \"child.lisp\")) "
    "(when-defined \"ENABLED\" (include \"child.lisp\")) "
    "(when-defined \"NEVER\" (include \"does-not-exist.lisp\")) "
    "(when-defined \"ENABLED\" (when-not-defined \"CHILD_FLAG\" (assert false))) "
    "(when-not-defined \"ENABLED\" (when-defined \"CHILD_FLAG\" (assert false)) 19)";
  write_file(main_path, root_source);
  SourceRegistry registry = { .dynamic = true };
  uint32_t source_id = UINT32_MAX;
  assert(register_source_file(&registry, main_path, root_source, strlen(root_source), &source_id));
  ProgramMetadata metadata = {0};
  ParseDiagnostic diagnostic = {0};
  assert(parse_source_with_includes_diagnostic_metadata_definitions(
    &interpreter, root_source, strlen(root_source), main_path, &registry,
    &enabled, &metadata, &error, &diagnostic
  ));
  assert(metadata.instructions_count == 2);
  assert(strcmp(metadata.instructions->name, "include-once") == 0);
  assert(strcmp(metadata.instructions->next->name, "from-child") == 0);
  assert(metadata.instructions->has_source_location);
  assert(metadata.instructions->source_location.source_id == 1);
  assert(registry.count == 2);
  EvalOutcome included = evaluate(&interpreter, NULL, NULL);
  assert(included.kind == EVAL_OK);
  assert(included.result.as.value.as.u32 == 17);
  clean_evaluation(&interpreter);
  clean_symbols(&interpreter);
  clean_expressions(&interpreter);
  free_program_metadata(&metadata);
  clean_source_registry(&registry);

  // With the flag absent, neither include is opened; the other branch wins.
  registry = (SourceRegistry) { .dynamic = true };
  assert(register_source_file(&registry, main_path, root_source, strlen(root_source), &source_id));
  bool parsed_without_flag = parse_source_with_includes_diagnostic_metadata_definitions(
    &interpreter, root_source, strlen(root_source), main_path, &registry,
    NULL, &metadata, &error, &diagnostic
  );
  if (!parsed_without_flag) fprintf(stderr, "Parse failed without flag: %s\n", error);
  assert(parsed_without_flag);
  assert(metadata.instructions_count == 0);
  EvalOutcome without_flag = evaluate(&interpreter, NULL, NULL);
  assert(without_flag.kind == EVAL_OK);
  assert(without_flag.result.as.value.as.u32 == 19);
  clean_evaluation(&interpreter);
  clean_symbols(&interpreter);
  clean_expressions(&interpreter);
  free_program_metadata(&metadata);
  clean_source_registry(&registry);

  // Lexically invalid or unterminated conditional syntax is still rejected,
  // even for excluded bodies. Semantic expressions inside are not validated.
  check_failure(&interpreter, "(when-defined ENABLED 1)", &enabled, "literal string");
  check_failure(&interpreter, "(when-defined \"\" 1)", &enabled, "nonempty");
  check_failure(&interpreter, "(when-not-defined \"ENABLED\" 1", &enabled, "Unterminated");
  check_failure(&interpreter, "(when-not-defined \"ENABLED\" \"unfinished)", &enabled, "Unterminated string");
  check_failure(&interpreter, "(when-not-defined \"ENABLED\" #| unfinished", &enabled, "Unterminated block comment");
  check_failure(&interpreter, "(when-defined \"ENABLED\" (bad", &enabled, "Unterminated list");

  // Disabled source maps do not affect flag selection or include handling.
  InterpreterStorage no_map_storage = storage;
  no_map_storage.expression_source_locations = NULL;
  no_map_storage.expression_source_location_capacity = 0;
  Interpreter no_map = {0};
  assert(configure_interpreter_storage(&no_map, &no_map_storage));
  check_result(&no_map, skipped, &enabled, 9, 2);

  assert(unlink(child_path) == 0);
  assert(unlink(main_path) == 0);
  assert(rmdir(directory) == 0);
  puts("Parser compile-time condition tests passed");
  return 0;
}
