#define _POSIX_C_SOURCE 200809L

#include <assert.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../../src/evaluate.h"
#include "../../src/parse.h"
#include "../../src/source-registry.h"
#include "../../src/storage.h"

// Keep the test assertions indexed while verifying linked-list traversal.
static const ProgramInstruction *instruction_at(
  const ProgramMetadata *metadata,
  size_t index
) {
  assert(index < metadata->instructions_count);
  const ProgramInstruction *instruction = metadata->instructions;
  for (size_t i = 0; i < index; ++i) {
    assert(instruction != NULL);
    instruction = instruction->next;
  }
  assert(instruction != NULL);
  return instruction;
}

static const ProgramMetadataArg *arg_at(
  const ProgramInstruction *instruction,
  size_t index
) {
  assert(index < instruction->argc);
  const ProgramMetadataArg *arg = instruction->args;
  for (size_t i = 0; i < index; ++i) {
    assert(arg != NULL);
    arg = arg->next;
  }
  assert(arg != NULL);
  return arg;
}

static void check_string_arg(const ProgramMetadataArg *arg, const char *text, size_t length) {
  assert(arg->value.type == TYPE_STRING);
  assert(arg->value.as.string.length == length);
  assert(memcmp(arg->value.as.string.data, text, length) == 0);
  assert(arg->value.as.string.data[length] == '\0');
}

static void check_parse_failure(
  Interpreter *interpreter,
  ProgramMetadata *metadata,
  const char *source,
  const char *message
) {
  char error[ERR_MSG_SIZE] = {0};
  assert(!parse_source_with_metadata(interpreter, source, strlen(source), metadata, &error));
  assert(strstr(error, message) != NULL);
  assert(metadata->instructions_count == 0);
  assert(metadata->instructions == NULL);
  assert(metadata->instructions_tail == NULL);
  assert(interpreter->expression_count == 0);
  assert(interpreter->expression_allocation_count == 0);
}

static void write_file(const char *path, const char *source) {
  FILE *file = fopen(path, "wb");
  assert(file != NULL);
  size_t size = strlen(source);
  assert(fwrite(source, 1, size, file) == size);
  assert(fclose(file) == 0);
}

int main(void) {
  static Expression expressions[128] = {0};
  static ExpressionSourceLocation locations[128] = {0};
  static ExpressionAllocation expression_allocations[128] = {0};
  static Symbol symbols[512] = {0};
  static EvalRuntimeAllocation runtime_allocations[128] = {0};
  static uint32_t deferred_indices[32] = {0};
  InterpreterStorage storage = {
    .expressions = expressions,
    .expression_capacity = 128,
    .expression_source_locations = locations,
    .expression_source_location_capacity = 128,
    .expression_allocations = expression_allocations,
    .expression_allocation_capacity = 128,
    .symbols = symbols,
    .symbol_capacity = 512,
    .runtime_allocations = runtime_allocations,
    .runtime_allocation_capacity = 128,
    .deferred_expression_indices = deferred_indices,
    .deferred_expression_capacity = 32,
  };
  Interpreter interpreter = {0};
  assert(configure_interpreter_storage(&interpreter, &storage));

  const char *source =
    "(instruction \"symbols-capacity\" 4096)\n"
    "(instruction \"print-result\")\n"
    "(instruction \"misc\" -12 1.25 \"A\\0B\" \"\\n\" 4_294_967_295)\n"
    "(+ 10 (instruction \"nested\" \"value\") 20)\n"
    "(instruction \"print-result\")\n";
  ProgramMetadata metadata = {0};
  char error[ERR_MSG_SIZE] = {0};
  assert(parse_source_with_metadata(&interpreter, source, strlen(source), &metadata, &error));
  assert(metadata.instructions_count == 5);
  assert(metadata.instructions_tail == instruction_at(&metadata, 4));
  assert(metadata.instructions_tail->next == NULL);
  assert(strcmp(instruction_at(&metadata, 0)->name, "symbols-capacity") == 0);
  assert(instruction_at(&metadata, 0)->argc == 1);
  assert(arg_at(instruction_at(&metadata, 0), 0)->value.type == TYPE_U32);
  assert(arg_at(instruction_at(&metadata, 0), 0)->value.as.u32 == 4096);
  assert(strcmp(instruction_at(&metadata, 1)->name, "print-result") == 0);
  assert(instruction_at(&metadata, 1)->argc == 0);
  assert(instruction_at(&metadata, 1)->args == NULL);
  assert(strcmp(instruction_at(&metadata, 2)->name, "misc") == 0);
  assert(instruction_at(&metadata, 2)->argc == 5);
  assert(instruction_at(&metadata, 2)->args_tail == arg_at(instruction_at(&metadata, 2), 4));
  assert(instruction_at(&metadata, 2)->args_tail->next == NULL);
  assert(arg_at(instruction_at(&metadata, 2), 0)->value.type == TYPE_I32);
  assert(arg_at(instruction_at(&metadata, 2), 0)->value.as.i32 == -12);
  assert(arg_at(instruction_at(&metadata, 2), 1)->value.type == TYPE_F32);
  assert(arg_at(instruction_at(&metadata, 2), 1)->value.as.f32 == 1.25f);
  check_string_arg(arg_at(instruction_at(&metadata, 2), 2), "A\0B", 3);
  check_string_arg(arg_at(instruction_at(&metadata, 2), 3), "\n", 1);
  assert(arg_at(instruction_at(&metadata, 2), 4)->value.type == TYPE_U32);
  assert(arg_at(instruction_at(&metadata, 2), 4)->value.as.u32 == UINT32_MAX);
  assert(strcmp(instruction_at(&metadata, 3)->name, "nested") == 0);
  check_string_arg(arg_at(instruction_at(&metadata, 3), 0), "value", 5);
  assert(strcmp(instruction_at(&metadata, 4)->name, "print-result") == 0);

  const uint32_t expected_lines[] = {1, 2, 3, 4, 5};
  for (size_t i = 0; i < metadata.instructions_count; ++i) {
    const ProgramInstruction *instruction = instruction_at(&metadata, i);
    assert(instruction->has_source_location);
    assert(instruction->source_location.source_id == 0);
    assert(instruction->source_location.line == expected_lines[i]);
    assert(instruction->source_location.column == (i == 3 ? 7u : 1u));
  }
  assert(interpreter.expression_count == 4); // (+ 10 20) only
  assert(expressions[0].kind == EXPR_LIST);
  assert(expressions[0].first_child == 1);
  assert(expressions[1].next == 2);
  assert(expressions[2].next == 3);
  assert(expressions[3].next == EXPR_NONE);
  EvalOutcome outcome = evaluate(&interpreter, NULL, NULL);
  assert(outcome.kind == EVAL_OK);
  assert(outcome.result.as.value.as.u32 == 30);
  clean_evaluation(&interpreter);
  clean_symbols(&interpreter);

  // Metadata is independent of the expression and runtime allocations.
  clean_expressions(&interpreter);
  assert(metadata.instructions_count == 5);
  assert(metadata.instructions_tail == instruction_at(&metadata, 4));
  assert(metadata.instructions_tail->next == NULL);
  assert(strcmp(instruction_at(&metadata, 0)->name, "symbols-capacity") == 0);
  free_program_metadata(&metadata);
  free_program_metadata(&metadata);
  assert(
    metadata.instructions == NULL &&
    metadata.instructions_tail == NULL &&
    metadata.instructions_count == 0
  );

  // Appending many instructions and many arguments preserves the order
  // without moving any previously collected linked-list nodes.
  char large_source[8192] = {'\0'};
  size_t length = 0;
  for (size_t i = 0; i < 128; ++i) {
    int written = snprintf(
      large_source + length,
      sizeof(large_source) - length,
      "(instruction \"item\" %zu)\n",
      i
    );
    assert(written > 0);
    assert((size_t)written < sizeof(large_source) - length);
    length += (size_t)written;
  }
  int written = snprintf(
    large_source + length,
    sizeof(large_source) - length,
    "(instruction \"many\""
  );
  assert(written > 0);
  assert((size_t)written < sizeof(large_source) - length);
  length += (size_t)written;
  for (size_t i = 0; i < 128; ++i) {
    written = snprintf(
      large_source + length,
      sizeof(large_source) - length,
      " %zu",
      i
    );
    assert(written > 0);
    assert((size_t)written < sizeof(large_source) - length);
    length += (size_t)written;
  }
  assert(length + 2 < sizeof(large_source));
  large_source[length] = ')';
  length++;
  large_source[length] = '\0';

  assert(parse_source_with_metadata(
    &interpreter, large_source, length, &metadata, &error
  ));
  assert(interpreter.expression_count == 0);
  assert(metadata.instructions_count == 129);
  const ProgramInstruction *instruction = metadata.instructions;
  for (size_t i = 0; i < 128; ++i) {
    assert(instruction != NULL);
    assert(strcmp(instruction->name, "item") == 0);
    assert(instruction->argc == 1);
    assert(instruction->args != NULL);
    assert(instruction->args->value.type == TYPE_U32);
    assert(instruction->args->value.as.u32 == i);
    assert(instruction->args_tail == instruction->args);
    instruction = instruction->next;
  }
  assert(instruction == metadata.instructions_tail);
  assert(strcmp(instruction->name, "many") == 0);
  assert(instruction->argc == 128);
  assert(instruction->next == NULL);
  const ProgramMetadataArg *arg = instruction->args;
  for (size_t i = 0; i < 128; ++i) {
    assert(arg != NULL);
    assert(arg->value.type == TYPE_U32);
    assert(arg->value.as.u32 == i);
    if (i == 127) assert(arg == instruction->args_tail);
    arg = arg->next;
  }
  assert(arg == NULL);
  free_program_metadata(&metadata);
  assert(metadata.instructions == NULL);
  assert(metadata.instructions_tail == NULL);
  assert(metadata.instructions_count == 0);

  // Re-parsing frees previous instruction data, even on failure.
  const char *old_source = "(instruction \"old\" \"text\")";
  assert(parse_source_with_metadata(
    &interpreter, old_source, strlen(old_source), &metadata, &error
  ));
  check_parse_failure(
    &interpreter, &metadata,
    "(instruction \"a\" 1) (instruction \"b\" (println \"not\" \"literal\"))",
    "arguments must resolve to strings or numbers"
  );
  check_parse_failure(&interpreter, &metadata, "(instruction)", "expects a parse-time string name");
  check_parse_failure(
    &interpreter,
    &metadata,
    "(instruction name 2)",
    "expects a parse-time string name"
  );
  check_parse_failure(&interpreter, &metadata, "(instruction \"\" 2)", "name must be nonempty");
  check_parse_failure(&interpreter, &metadata, "(instruction \"a\\0b\")", "contain no null bytes");
  check_parse_failure(
    &interpreter,
    &metadata,
    "(instruction \"a\" value)",
    "arguments must resolve to strings or numbers"
  );
  check_parse_failure(&interpreter, &metadata, "(instruction \"a\" 12no)", "numeric literal");
  check_parse_failure(&interpreter, &metadata, "(instruction \"a\" 4294967296)", "numeric literal");
  check_parse_failure(
    &interpreter,
    &metadata,
    "(instruction \"a\"",
    "Unterminated macro expression list"
  );
  check_parse_failure(&interpreter, &metadata, "(instruction \"a\" 42) (do", "Unterminated list");

  // Without a source map, directives still collect, but report no locations.
  InterpreterStorage no_map_storage = storage;
  no_map_storage.expression_source_locations = NULL;
  no_map_storage.expression_source_location_capacity = 0;
  Interpreter unmapped = {0};
  assert(configure_interpreter_storage(&unmapped, &no_map_storage));
  const char *unmapped_source = "(instruction \"unknown\" 42)";
  assert(parse_source_with_metadata(
    &unmapped, unmapped_source, strlen(unmapped_source), &metadata, &error
  ));
  assert(metadata.instructions_count == 1);
  assert(!instruction_at(&metadata, 0)->has_source_location);
  free_program_metadata(&metadata);
  clean_expressions(&unmapped);

  // Existing parsing APIs also erase instructions, safely discarding metadata.
  const char *discard_source = "(instruction \"x\") 123";
  assert(parse_source(&unmapped, discard_source, strlen(discard_source), &error));
  assert(unmapped.expression_count == 1);
  assert(unmapped.storage.expressions[0].kind == EXPR_U32);
  clean_expressions(&unmapped);

  // Included files contribute instructions in encounter order and retain
  // source IDs and include provenance through the same SourceRegistry.
  char directory[] = "/tmp/lispico-parser-instructions-XXXXXX";
  assert(mkdtemp(directory) != NULL);
  char main_path[PATH_MAX];
  char child_path[PATH_MAX];
  snprintf(main_path, sizeof(main_path), "%s/main.lisp", directory);
  snprintf(child_path, sizeof(child_path), "%s/child.lisp", directory);
  const char *main_source =
    "(instruction \"main-first\")\n"
    "(include \"child.lisp\")\n"
    "(instruction \"main-last\")\n"
    "12\n";
  const char *child_source =
    "(instruction \"child\" \"bytes\")\n"
    "30\n";
  write_file(main_path, main_source);
  write_file(child_path, child_source);
  SourceRegistry registry = { .dynamic = true };
  uint32_t source_id = 0;
  assert(register_source_file(&registry, main_path, main_source, strlen(main_source), &source_id));
  assert(source_id == 0);
  ParseDiagnostic diagnostic = {0};
  assert(parse_source_with_includes_diagnostic_metadata(
    &interpreter,
    main_source,
    strlen(main_source),
    main_path,
    &registry,
    &metadata,
    &error,
    &diagnostic
  ));
  assert(metadata.instructions_count == 3);
  assert(strcmp(instruction_at(&metadata, 0)->name, "main-first") == 0);
  assert(strcmp(instruction_at(&metadata, 1)->name, "child") == 0);
  assert(strcmp(instruction_at(&metadata, 2)->name, "main-last") == 0);
  assert(instruction_at(&metadata, 1)->source_location.source_id == 1);
  assert(instruction_at(&metadata, 1)->source_location.line == 1);
  assert(instruction_at(&metadata, 2)->source_location.source_id == 0);
  const SourceFile *child = get_source_file(
    &registry,
    instruction_at(&metadata, 1)->source_location.source_id
  );
  assert(child != NULL && child->has_include_location);
  assert(child->include_location.line == 2);
  assert(interpreter.expression_count == 2);
  assert(expressions[0].kind == EXPR_U32);
  assert(expressions[1].kind == EXPR_U32);
  free_program_metadata(&metadata);
  clean_source_registry(&registry);
  clean_expressions(&interpreter);

  // Included metadata owns its string bytes even when source mapping is
  // disabled and the included source is discarded immediately after parsing.
  assert(parse_source_with_includes_diagnostic_metadata(
    &unmapped,
    main_source,
    strlen(main_source),
    main_path,
    NULL,
    &metadata,
    &error,
    &diagnostic
  ));
  assert(metadata.instructions_count == 3);
  assert(!instruction_at(&metadata, 1)->has_source_location);
  check_string_arg(arg_at(instruction_at(&metadata, 1), 0), "bytes", 5);
  free_program_metadata(&metadata);
  clean_expressions(&unmapped);

  // A failure in an included file discards all previously collected metadata
  // and expressions, including instructions from the root source.
  write_file(child_path, "(instruction \"before-error\" \"payload\")\n(+ 1 2\n");
  SourceRegistry failure_registry = { .dynamic = true };
  assert(register_source_file(
    &failure_registry, main_path, main_source, strlen(main_source), &source_id
  ));
  assert(!parse_source_with_includes_diagnostic_metadata(
    &interpreter,
    main_source,
    strlen(main_source),
    main_path,
    &failure_registry,
    &metadata,
    &error,
    &diagnostic
  ));
  assert(strstr(error, "Unterminated list") != NULL);
  assert(diagnostic.has_location);
  assert(strstr(diagnostic.path, "child.lisp") != NULL);
  assert(
    metadata.instructions == NULL &&
    metadata.instructions_tail == NULL &&
    metadata.instructions_count == 0
  );
  assert(interpreter.expression_count == 0);
  clean_source_registry(&failure_registry);

  assert(unlink(child_path) == 0);
  assert(unlink(main_path) == 0);
  assert(rmdir(directory) == 0);

  clean_expressions(&unmapped);
  puts("Parser instruction metadata tests passed");
  return 0;
}
