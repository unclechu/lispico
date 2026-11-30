#define _POSIX_C_SOURCE 200809L

#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../../src/evaluate.h"
#include "../../src/parse.h"
#include "../../src/source-registry.h"
#include "../../src/storage.h"

static void write_file(const char *path, const char *text) {
  FILE *file = fopen(path, "wb");
  assert(file != NULL);
  size_t length = strlen(text);
  assert(fwrite(text, 1, length, file) == length);
  assert(fclose(file) == 0);
}

static void check_parse(
  Interpreter *interpreter,
  const char *main_path,
  const char *source,
  size_t expected_expression_count,
  size_t expected_instructions_count,
  size_t expected_source_count,
  bool evaluate_program
) {
  SourceRegistry registry = { .dynamic = true };
  uint32_t main_id = UINT32_MAX;
  assert(register_source_file(
    &registry, main_path, source, strlen(source), &main_id
  ));
  assert(main_id == 0);

  char error[ERR_MSG_SIZE] = {'\0'};
  ParseDiagnostic diagnostic = {0};
  ProgramMetadata metadata = {0};
  assert(parse_source_with_includes_diagnostic_metadata(
    interpreter, source, strlen(source), main_path, &registry,
    &metadata, &error, &diagnostic
  ));
  assert(interpreter->expression_count == expected_expression_count);
  assert(metadata.instructions_count == expected_instructions_count);
  assert(registry.count == expected_source_count);

  size_t include_once_count = 0;
  const ProgramInstruction *instruction = metadata.instructions;
  while (instruction != NULL) {
    assert(instruction->name != NULL);
    assert(instruction->has_source_location);
    assert(instruction->source_location.line > 0);
    assert(get_source_file(&registry, instruction->source_location.source_id) != NULL);
    if (strcmp(instruction->name, "include-once") == 0) {
      assert(instruction->argc == 0);
      assert(instruction->args == NULL);
      include_once_count++;
    }
    instruction = instruction->next;
  }
  assert(include_once_count == (expected_instructions_count == 0 ? 0u : 1u));
  if (evaluate_program) {
    EvalOutcome result = evaluate(interpreter, NULL, NULL);
    assert(result.kind == EVAL_OK);
    clean_evaluation(interpreter);
    clean_symbols(interpreter);
  }
  free_program_metadata(&metadata);
  clean_expressions(interpreter);
  clean_source_registry(&registry);
}

static void check_failure(
  Interpreter *interpreter,
  const char *main_path,
  const char *source,
  const char *expected
) {
  SourceRegistry registry = { .dynamic = true };
  uint32_t main_id = UINT32_MAX;
  assert(register_source_file(
    &registry, main_path, source, strlen(source), &main_id
  ));
  assert(main_id == 0);
  char error[ERR_MSG_SIZE] = {'\0'};
  ParseDiagnostic diagnostic = {0};
  ProgramMetadata metadata = {0};
  assert(!parse_source_with_includes_diagnostic_metadata(
    interpreter, source, strlen(source), main_path, &registry,
    &metadata, &error, &diagnostic
  ));
  assert(strstr(error, expected) != NULL);
  assert(diagnostic.has_location);
  assert(interpreter->expression_count == 0);
  assert(interpreter->expression_allocation_count == 0);
  assert(metadata.instructions_count == 0);
  assert(metadata.instructions == NULL);
  free_program_metadata(&metadata);
  clean_source_registry(&registry);
}

int main(void) {
  static Expression expressions[256] = {0};
  static ExpressionSourceLocation locations[256] = {0};
  static ExpressionAllocation allocations[256] = {0};
  static Symbol symbols[512] = {0};
  static EvalRuntimeAllocation runtime[256] = {0};
  static uint32_t deferred[64] = {0};
  InterpreterStorage storage = {
    .expressions = expressions,
    .expression_capacity = 256,
    .expression_source_locations = locations,
    .expression_source_location_capacity = 256,
    .expression_allocations = allocations,
    .expression_allocation_capacity = 256,
    .symbols = symbols,
    .symbol_capacity = 512,
    .runtime_allocations = runtime,
    .runtime_allocation_capacity = 256,
    .deferred_expression_indices = deferred,
    .deferred_expression_capacity = 64,
  };
  Interpreter interpreter = {0};
  assert(configure_interpreter_storage(&interpreter, &storage));

  char directory[] = "/tmp/lispico-include-once-XXXXXX";
  assert(mkdtemp(directory) != NULL);
  char main_path[PATH_MAX] = {'\0'};
  char once_path[PATH_MAX] = {'\0'};
  char alias_path[PATH_MAX] = {'\0'};
  char hard_path[PATH_MAX] = {'\0'};
  char plain_path[PATH_MAX] = {'\0'};
  char relay_path[PATH_MAX] = {'\0'};
  char cycle_path[PATH_MAX] = {'\0'};
  char parent_path[PATH_MAX] = {'\0'};
  char child_path[PATH_MAX] = {'\0'};
  snprintf(main_path, sizeof(main_path), "%s/main.lisp", directory);
  snprintf(once_path, sizeof(once_path), "%s/once.lisp", directory);
  snprintf(alias_path, sizeof(alias_path), "%s/alias.lisp", directory);
  snprintf(hard_path, sizeof(hard_path), "%s/hard.lisp", directory);
  snprintf(plain_path, sizeof(plain_path), "%s/plain.lisp", directory);
  snprintf(relay_path, sizeof(relay_path), "%s/relay.lisp", directory);
  snprintf(cycle_path, sizeof(cycle_path), "%s/cycle.lisp", directory);
  snprintf(parent_path, sizeof(parent_path), "%s/parent.lisp", directory);
  snprintf(child_path, sizeof(child_path), "%s/child.lisp", directory);

  // Repeated includes are suppressed, and the instruction is collected once.
  const char *once_source =
    "(instruction \"custom\" 123)\n"
    "(instruction \"include-once\")\n"
    "(var \"once-value\" 7)\n";
  write_file(once_path, once_source);
  const char *main_source =
    "(include \"once.lisp\")\n"
    "(include \"once.lisp\")\n"
    "(assert (== once-value 7))\n";
  write_file(main_path, main_source);
  check_parse(&interpreter, main_path, main_source, 10, 2, 2, true);

  // Filesystem aliases share a device/inode identity, even through symlinks.
  assert(symlink("once.lisp", alias_path) == 0);
  assert(link(once_path, hard_path) == 0);
  const char *alias_source =
    "(include \"once.lisp\")\n"
    "(include \"alias.lisp\")\n"
    "(include \"hard.lisp\")\n"
    "(assert (== once-value 7))\n";
  check_parse(&interpreter, main_path, alias_source, 10, 2, 2, true);

  // Once takes effect when the directive is seen, preventing active cycles.
  const char *recursive_source =
    "(instruction \"include-once\")\n"
    "(include \"relay.lisp\")\n"
    "(var \"root-value\" 9)\n";
  write_file(main_path, recursive_source);
  write_file(relay_path, "(include \"main.lisp\")\n");
  check_parse(&interpreter, main_path, recursive_source, 4, 1, 2, true);

  // Re-entering the main source directly is also suppressed after opting in.
  const char *self_source =
    "(instruction \"include-once\")\n"
    "(include \"main.lisp\")\n"
    "42\n";
  write_file(main_path, self_source);
  check_parse(&interpreter, main_path, self_source, 1, 1, 1, true);

  // A file whose directive appears in an include inside a list still uses
  // its own file-level depth; no extra (do) is introduced by an include.
  const char *nested_source =
    "(do (include \"once.lisp\") (include \"alias.lisp\"))\n";
  write_file(main_path, nested_source);
  check_parse(&interpreter, main_path, nested_source, 6, 2, 2, true);

  // Plain includes are still repeatable, and normal circular includes fail.
  write_file(plain_path, "7\n");
  const char *plain_source = "(include \"plain.lisp\") (include \"plain.lisp\")";
  check_parse(&interpreter, main_path, plain_source, 2, 0, 3, true);
  write_file(cycle_path, "(include \"cycle.lisp\")\n");
  check_failure(&interpreter, main_path, "(include \"cycle.lisp\")", "Circular include");

  // The directive is file-level and must precede ordinary expressions or
  // includes. Other metadata declarations may precede it.
  check_failure(
    &interpreter, main_path,
    "123 (instruction \"include-once\")",
    "must precede source expressions"
  );
  check_failure(
    &interpreter, main_path,
    "(do (instruction \"include-once\"))",
    "must precede source expressions"
  );
  check_failure(
    &interpreter, main_path,
    "(include \"plain.lisp\") (instruction \"include-once\")",
    "must precede source expressions"
  );
  check_failure(
    &interpreter, main_path,
    "(instruction \"include-once\" 1)",
    "takes no arguments"
  );

  // Earlier cycles must fail even if the directive appears later in a file.
  write_file(parent_path,
    "(include \"child.lisp\")\n"
    "(instruction \"include-once\")\n"
  );
  write_file(child_path, "(include \"parent.lisp\")\n");
  check_failure(
    &interpreter, parent_path,
    "(include \"child.lisp\")\n(instruction \"include-once\")\n",
    "Circular include"
  );

  // An included directive remains in metadata when source mapping is off.
  InterpreterStorage no_map_storage = storage;
  no_map_storage.expression_source_locations = NULL;
  no_map_storage.expression_source_location_capacity = 0;
  Interpreter no_map = {0};
  assert(configure_interpreter_storage(&no_map, &no_map_storage));
  const char *no_map_source =
    "(include \"once.lisp\")\n"
    "(include \"once.lisp\")\n";
  ProgramMetadata metadata = {0};
  char error[ERR_MSG_SIZE] = {'\0'};
  assert(parse_source_with_includes_diagnostic_metadata(
    &no_map, no_map_source, strlen(no_map_source), main_path, NULL,
    &metadata, &error, NULL
  ));
  assert(metadata.instructions_count == 2);
  assert(no_map.expression_count == 4);
  assert(!metadata.instructions->has_source_location);
  assert(!metadata.instructions->next->has_source_location);
  free_program_metadata(&metadata);
  clean_expressions(&no_map);

  // Include-once bookkeeping does not survive from one parse into the next.
  assert(parse_source_with_includes_diagnostic_metadata(
    &no_map, no_map_source, strlen(no_map_source), main_path, NULL,
    &metadata, &error, NULL
  ));
  assert(no_map.expression_count == 4);
  assert(metadata.instructions_count == 2);
  free_program_metadata(&metadata);
  clean_expressions(&no_map);

  // Existing include-aware entry points also honor include-once when the
  // host does not request metadata.
  assert(parse_source_with_includes(
    &no_map, no_map_source, strlen(no_map_source), main_path, NULL, &error
  ));
  assert(no_map.expression_count == 4);
  clean_expressions(&no_map);

  assert(unlink(child_path) == 0);
  assert(unlink(parent_path) == 0);
  assert(unlink(cycle_path) == 0);
  assert(unlink(relay_path) == 0);
  assert(unlink(plain_path) == 0);
  assert(unlink(hard_path) == 0);
  assert(unlink(alias_path) == 0);
  assert(unlink(once_path) == 0);
  assert(unlink(main_path) == 0);
  assert(rmdir(directory) == 0);

  puts("Parser include-once tests passed");
  return 0;
}
