#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../../src/parse.h"
#include "../../src/storage.h"

#define TEST_EXPRESSION_CAPACITY (PARSER_MAX_DEPTH + 8u)
#define TEST_ALLOCATION_CAPACITY 4u

static void check_zeroed(const void *data, size_t size) {
  const unsigned char *bytes = data;
  for (size_t i = 0; i < size; ++i) assert(bytes[i] == 0);
}

static void check_empty(const Interpreter *interpreter, const ProgramMetadata *metadata) {
  const InterpreterStorage *storage = &interpreter->storage;
  assert(interpreter->expression_count == 0);
  assert(interpreter->expression_allocation_count == 0);
  assert(metadata->instructions == NULL);
  assert(metadata->instructions_tail == NULL);
  assert(metadata->instructions_count == 0);
  check_zeroed(storage->expressions, storage->expression_capacity * sizeof(Expression));
  check_zeroed(
    storage->expression_allocations,
    storage->expression_allocation_capacity * sizeof(ExpressionAllocation)
  );
  if (storage->expression_source_locations != NULL)
    check_zeroed(
      storage->expression_source_locations,
      storage->expression_source_location_capacity * sizeof(ExpressionSourceLocation)
    );
  assert(get_expression_source_location(interpreter, 0) == NULL);
  assert(get_expression_allocation(interpreter, 0) == NULL);
}

static void check_success(
  Interpreter *interpreter,
  ProgramMetadata *metadata,
  const char *source,
  size_t count,
  size_t allocations
) {
  char error[ERR_MSG_SIZE] = {0};
  assert(parse_source_with_metadata(interpreter, source, strlen(source), metadata, &error));
  assert(error[0] == '\0');
  assert(interpreter->expression_count == count);
  assert(interpreter->expression_allocation_count == allocations);
  if (count != 0) {
    const ExpressionSourceLocation *location = get_expression_source_location(
      interpreter, (uint32_t)count - 1u
    );
    assert((location != NULL) == (interpreter->storage.expression_source_locations != NULL));
  }
  assert(get_expression_source_location(interpreter, (uint32_t)count) == NULL);
}

static void check_failure_bytes(
  Interpreter *interpreter,
  ProgramMetadata *metadata,
  const char *source,
  size_t length,
  const char *expected
) {
  // Every failure replaces a successful parse with live expression and metadata storage.
  check_success(interpreter, metadata, "(instruction \"old\" \"argument\") \"old\"", 1, 1);
  assert(metadata->instructions_count == 1);
  char error[ERR_MSG_SIZE] = {0};
  assert(!parse_source_with_metadata(interpreter, source, length, metadata, &error));
  assert(strstr(error, expected) != NULL);
  check_empty(interpreter, metadata);

  // Reuse the same interpreter and metadata object immediately, without cleanup.
  check_success(interpreter, metadata, "(instruction \"new\") (42 \"fresh\")", 3, 1);
  assert(metadata->instructions_count == 1);
  assert(strcmp(metadata->instructions->name, "new") == 0);
  assert(metadata->instructions->next == NULL);
  const Expression *expressions = interpreter->storage.expressions;
  assert(expressions[0].kind == EXPR_LIST);
  assert(expressions[0].first_child == 1);
  assert(expressions[0].next == EXPR_NONE);
  assert(expressions[1].kind == EXPR_U32);
  assert(expressions[1].data == 42);
  assert(expressions[1].next == 2);
  assert(expressions[2].kind == EXPR_STRING);
  assert(expressions[2].next == EXPR_NONE);
  const ExpressionAllocation *allocation = get_expression_allocation(
    interpreter, expressions[2].data
  );
  assert(allocation != NULL);
  assert(allocation->length == 5);
  assert(allocation->size == 6);
  assert(memcmp(allocation->data, "fresh", 6) == 0);
}

static void check_failure(
  Interpreter *interpreter,
  ProgramMetadata *metadata,
  const char *source,
  const char *expected
) {
  check_failure_bytes(interpreter, metadata, source, strlen(source), expected);
}

static void check_limits(bool mapped) {
  static Expression expressions[TEST_EXPRESSION_CAPACITY] = {0};
  static ExpressionSourceLocation locations[TEST_EXPRESSION_CAPACITY] = {0};
  static ExpressionAllocation allocations[TEST_ALLOCATION_CAPACITY] = {0};
  static EvalRuntimeAllocation runtime[1] = {0};
  static uint32_t deferred[1] = {0};
  InterpreterStorage storage = {
    .expressions = expressions,
    .expression_capacity = TEST_EXPRESSION_CAPACITY,
    .expression_source_locations = mapped ? locations : NULL,
    .expression_source_location_capacity = mapped ? TEST_EXPRESSION_CAPACITY : 0,
    .expression_allocations = allocations,
    .expression_allocation_capacity = TEST_ALLOCATION_CAPACITY,
    .runtime_allocations = runtime,
    .runtime_allocation_capacity = 1,
    .deferred_expression_indices = deferred,
    .deferred_expression_capacity = 1,
  };
  Interpreter interpreter = {0};
  ProgramMetadata metadata = {0};
  assert(configure_interpreter_storage(&interpreter, &storage));

  // Fill the expression table, including an allocated string, to its final slot.
  char sequence[2u * TEST_EXPRESSION_CAPACITY + 6u];
  memcpy(sequence, "\"x\" ", 4);
  for (size_t i = 1; i <= TEST_EXPRESSION_CAPACITY; ++i)
    memcpy(sequence + 4u + (i - 1u) * 2u, "1 ", 2);
  size_t end = 4u + (TEST_EXPRESSION_CAPACITY - 1u) * 2u;
  sequence[end] = '\0';
  check_success(&interpreter, &metadata, sequence, TEST_EXPRESSION_CAPACITY, 1);
  for (uint32_t i = 0; i < TEST_EXPRESSION_CAPACITY; ++i)
    assert(expressions[i].next == (i + 1u < TEST_EXPRESSION_CAPACITY ? i + 1u : EXPR_NONE));
  // The same full table must fit inside a transparent splice. The extra
  // space holds the opening keyword, delimiters and the terminating NUL.
  char full_splice[sizeof(sequence) + sizeof("(seq )")];
  int written = snprintf(full_splice, sizeof(full_splice), "(seq %s)", sequence);
  assert(written >= 0 && (size_t)written < sizeof(full_splice));
  check_success(&interpreter, &metadata, full_splice, TEST_EXPRESSION_CAPACITY, 1);
  sequence[end] = '1';
  sequence[end + 2u] = '\0';
  check_failure(&interpreter, &metadata, sequence, "Expression capacity exceeded");

  written = snprintf(full_splice, sizeof(full_splice), "(seq %s)", sequence);
  assert(written >= 0 && (size_t)written < sizeof(full_splice));
  check_failure(&interpreter, &metadata, full_splice, "Expression capacity exceeded");

  // A splice consumes neither an expression slot nor a text allocation.
  // The generated tree is exactly the same as `1 2 3 (+ 4 5 6) 7`.
  const char *spliced = "(seq (seq) 1 (seq 2 3)) (+ 4 (seq 5 (seq 6)) (seq)) 7";
  check_success(&interpreter, &metadata, spliced, 9, 1);
  for (uint32_t i = 0; i < 3; ++i) {
    assert(expressions[i].kind == EXPR_U32);
    // The first three leaf values and their next-sibling indices are 1, 2, 3.
    assert(expressions[i].data == i + 1u);
    assert(expressions[i].next == i + 1u);
    assert(expressions[i].first_child == EXPR_NONE);
  }
  assert(expressions[3].kind == EXPR_LIST);
  assert(expressions[3].first_child == 4);
  assert(expressions[3].next == 8);
  assert(expressions[4].kind == EXPR_NAME);
  assert(strcmp(allocations[expressions[4].data].data, "+") == 0);
  assert(expressions[4].next == 5);
  for (uint32_t i = 5; i <= 7; ++i) {
    assert(expressions[i].kind == EXPR_U32);
    // Argument values 4, 5 and 6 occupy expression indices 5, 6 and 7.
    assert(expressions[i].data == i - 1u);
    assert(expressions[i].next == (i == 7 ? EXPR_NONE : i + 1u));
    assert(expressions[i].first_child == EXPR_NONE);
  }
  assert(expressions[8].kind == EXPR_U32);
  assert(expressions[8].data == 7);
  assert(expressions[8].next == EXPR_NONE);
  if (mapped) {
    // Emitted children keep their own locations, not the `seq` keyword’s.
    for (uint32_t i = 0; i < 3; ++i) {
      const char digit = (char)('1' + i);
      assert(spliced[locations[i].byte_offset] == digit);
    }
  }
  check_success(&interpreter, &metadata, "(seq)", 0, 0);
  check_empty(&interpreter, &metadata);

  // Deduplicated text must remain usable even when the allocation table is full.
  check_success(&interpreter, &metadata, "a b c d \"a\" d", 6, TEST_ALLOCATION_CAPACITY);
  for (uint32_t i = 0; i < TEST_ALLOCATION_CAPACITY; ++i) {
    assert(expressions[i].data == i);
    assert(allocations[i].length == 1);
  }
  assert(expressions[4].data == expressions[0].data);
  assert(expressions[5].data == expressions[3].data);
  check_failure(&interpreter, &metadata, "a b c d \"a\" e", "Unable to allocate expression text");

  // An unescaped string also uses the last available byte for its terminator.
  char plain[EXPR_TEXT_SIZE + 3u];
  plain[0] = '"';
  memset(plain + 1, 'x', EXPR_TEXT_SIZE - 1u);
  plain[EXPR_TEXT_SIZE] = '"';
  plain[EXPR_TEXT_SIZE + 1u] = '\0';
  check_success(&interpreter, &metadata, plain, 1, 1);
  assert(allocations[0].length == EXPR_TEXT_SIZE - 1u);
  assert(allocations[0].size == EXPR_TEXT_SIZE);
  assert(memcmp(allocations[0].data, plain + 1, EXPR_TEXT_SIZE - 1u) == 0);
  assert(((const char *)allocations[0].data)[EXPR_TEXT_SIZE - 1u] == '\0');
  plain[EXPR_TEXT_SIZE] = 'x';
  plain[EXPR_TEXT_SIZE + 1u] = '"';
  plain[EXPR_TEXT_SIZE + 2u] = '\0';
  check_failure(&interpreter, &metadata, plain, "String literal is too long");

  // The text limit applies to decoded bytes, not source spelling.
  char text[2u * EXPR_TEXT_SIZE + 3u];
  text[0] = '"';
  for (size_t i = 0; i < EXPR_TEXT_SIZE; ++i) memcpy(text + 1u + 2u * i, "\\n", 2);
  end = 1u + 2u * (EXPR_TEXT_SIZE - 1u);
  text[end] = '"';
  text[end + 1u] = '\0';
  check_success(&interpreter, &metadata, text, 1, 1);
  assert(allocations[0].length == EXPR_TEXT_SIZE - 1u);
  assert(allocations[0].size == EXPR_TEXT_SIZE);
  const char *decoded = allocations[0].data;
  for (size_t i = 0; i < EXPR_TEXT_SIZE - 1u; ++i) assert(decoded[i] == '\n');
  assert(decoded[EXPR_TEXT_SIZE - 1u] == '\0');
  memcpy(text + end, "\\n\"", 4);
  check_failure(&interpreter, &metadata, text, "String literal is too long");

  char name[SYMBOL_NAME_SIZE + 1u];
  memset(name, 'a', SYMBOL_NAME_SIZE);
  name[SYMBOL_NAME_SIZE - 1u] = '\0';
  check_success(&interpreter, &metadata, name, 1, 1);
  assert(expressions[0].kind == EXPR_NAME);
  assert(allocations[0].length == SYMBOL_NAME_SIZE - 1u);
  assert(memcmp(allocations[0].data, name, SYMBOL_NAME_SIZE) == 0);
  name[SYMBOL_NAME_SIZE - 1u] = 'a';
  name[SYMBOL_NAME_SIZE] = '\0';
  check_failure(&interpreter, &metadata, name, "Name exceeds SYMBOL_NAME_SIZE");
  char atom[EXPR_TEXT_SIZE + 1u];
  memset(atom, 'a', EXPR_TEXT_SIZE);
  atom[EXPR_TEXT_SIZE] = '\0';
  check_failure(&interpreter, &metadata, atom, "Atom too long");

  char nested[2u * (PARSER_MAX_DEPTH + 1u) + 2u];
  memset(nested, '(', PARSER_MAX_DEPTH);
  nested[PARSER_MAX_DEPTH] = '1';
  memset(nested + PARSER_MAX_DEPTH + 1u, ')', PARSER_MAX_DEPTH);
  nested[2u * PARSER_MAX_DEPTH + 1u] = '\0';
  check_success(&interpreter, &metadata, nested, PARSER_MAX_DEPTH + 1u, 0);
  for (uint32_t i = 0; i < PARSER_MAX_DEPTH; ++i) {
    assert(expressions[i].kind == EXPR_LIST);
    assert(expressions[i].first_child == i + 1u);
    assert(expressions[i].next == EXPR_NONE);
  }
  assert(expressions[PARSER_MAX_DEPTH].kind == EXPR_U32);
  assert(expressions[PARSER_MAX_DEPTH].data == 1);
  memset(nested, '(', PARSER_MAX_DEPTH + 1u);
  nested[PARSER_MAX_DEPTH + 1u] = '1';
  memset(nested + PARSER_MAX_DEPTH + 2u, ')', PARSER_MAX_DEPTH + 1u);
  nested[2u * (PARSER_MAX_DEPTH + 1u) + 1u] = '\0';
  check_failure(&interpreter, &metadata, nested, "Maximum nesting depth exceeded");

  // A maximum-depth splice emits only its leaf, not the enclosing wrappers.
  const char splice_prefix[] = "(seq ";
  // sizeof includes `\0`, which accounts for one closing parenthesis per prefix.
  // The extra two bytes hold the leaf and the source’s terminating NUL.
  char splices[((PARSER_MAX_DEPTH + 1u) * sizeof(splice_prefix)) + 2u];
  for (size_t depth = PARSER_MAX_DEPTH; depth <= (PARSER_MAX_DEPTH + 1u); ++depth) {
    size_t used = 0;
    for (size_t i = 0; i < depth; ++i) {
      memcpy(splices + used, splice_prefix, sizeof(splice_prefix) - 1u); // Exclude `\0`.
      used += sizeof(splice_prefix) - 1u;
    }
    splices[used] = '1';
    used++;
    memset(splices + used, ')', depth);
    splices[used + depth] = '\0';
    if (depth == PARSER_MAX_DEPTH) {
      check_success(&interpreter, &metadata, splices, 1, 0);
      assert(expressions[0].kind == EXPR_U32);
      assert(expressions[0].data == 1);
    } else {
      check_failure(&interpreter, &metadata, splices, "Maximum nesting depth exceeded");
    }
  }
  check_failure(&interpreter, &metadata, "(seq (instruction \"partial\") 1", "Unterminated list");

  // Fail after allocating text and collecting new metadata, not just at the first token.
  const struct { const char *source; const char *error; } failures[] = {
    { "\"first\" (1 (2)", "Unterminated list" },
    { "\"first\" )", "Unexpected ')'" },
    { "\"first\" \"unfinished", "Unterminated string literal" },
    { "\"first\" \"raw\nnewline\"", "Unterminated string literal" },
    { "\"first\" \"bad\\q\"", "Unknown string escape sequence" },
    { "\"first\" \"bad\\", "Unterminated escape sequence" },
    { "\"first\" #| outer #| inner |#", "Unterminated block comment" },
    { "(instruction \"partial\" \"argument\") \"first\" (", "Unterminated list" },
    { "(macro \"temp\" (args) \"expanded\") (expand-macro \"temp\") )", "Unexpected ')'" },
    { "(expand-macro \"temp\")", "not defined before expansion" },
  };
  for (size_t i = 0; i < sizeof(failures) / sizeof(*failures); ++i)
    check_failure(&interpreter, &metadata, failures[i].source, failures[i].error);
  check_success(&interpreter, &metadata, "(macro \"temp\" (args) 7) (expand-macro \"temp\")", 1, 0);
  assert(expressions[0].data == 7);

  const char binary[] = { '1', ' ', '\0', '2' };
  check_failure_bytes(
    &interpreter, &metadata, binary, sizeof(binary), "Source contains a null byte"
  );
  check_failure_bytes(&interpreter, &metadata, NULL, 1, "Source pointer is NULL");
  char error[ERR_MSG_SIZE] = {0};
  assert(parse_source_with_metadata(&interpreter, NULL, 0, &metadata, &error));
  assert(error[0] == '\0');
  check_empty(&interpreter, &metadata);
  free_program_metadata(&metadata);
  clean_expressions(&interpreter);
}

int main(void) {
  check_limits(true);
  check_limits(false);
  puts("Parser limits and failure atomicity tests passed");
  return 0;
}
