#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../../src/parse.h"
#include "../../src/storage.h"

static void check_text(
  const Interpreter *interpreter,
  uint32_t index,
  const char *expected,
  uint32_t length
) {
  const Expression *expression = &interpreter->storage.expressions[index];
  const ExpressionAllocation *allocation = get_expression_allocation(
    interpreter, expression->data
  );
  assert(allocation != NULL);
  assert(allocation->element_type == TYPE_STRING);
  assert(allocation->length == length);
  assert(allocation->size == (size_t)length + 1u);
  assert(allocation->data != NULL);
  assert(memcmp(allocation->data, expected, length + 1u) == 0);
}

static void check_syntax(bool mapped) {
  static Expression expressions[64] = {0};
  static ExpressionSourceLocation locations[64] = {0};
  static ExpressionAllocation allocations[32] = {0};
  static EvalRuntimeAllocation runtime[1] = {0};
  static uint32_t deferred[1] = {0};
  InterpreterStorage storage = {
    .expressions = expressions,
    .expression_capacity = 64,
    .expression_source_locations = mapped ? locations : NULL,
    .expression_source_location_capacity = mapped ? 64 : 0,
    .expression_allocations = allocations,
    .expression_allocation_capacity = 32,
    .runtime_allocations = runtime,
    .runtime_allocation_capacity = 1,
    .deferred_expression_indices = deferred,
    .deferred_expression_capacity = 1,
  };
  Interpreter interpreter = {0};
  assert(configure_interpreter_storage(&interpreter, &storage));

  const char *source =
    "#!/usr/bin/env lispico\r\n"
    "; ignored ( \" #|\r\n"
    "#| outer ) \" #| inner (; |#\r\n"
    "still ignored |#\r\n"
    "(tag \"\" \"\\\"\\\\\\n\\r\\t\\0\" \"A\\0B\" \"A\\0C\" \"A\\0B\" tag \"tag\"\r\n"
    " (42 -7 1.25) ())\r\n"
    "a#| ignored |#b\";#|()|#\"; trailing comment";
  char error[ERR_MSG_SIZE] = {0};
  assert(parse_source(&interpreter, source, strlen(source), &error));
  assert(error[0] == '\0');

  // Expected AST in allocation order, with every child and sibling link.
  const struct {
    ExpressionKind kind;
    uint32_t first_child;
    uint32_t next;
    uint32_t line;
    uint32_t column;
  } expected[] = {
    { EXPR_LIST,   1,         14,        5, 1 },
    { EXPR_NAME,   EXPR_NONE, 2,         5, 2 },
    { EXPR_STRING, EXPR_NONE, 3,         5, 6 },
    { EXPR_STRING, EXPR_NONE, 4,         5, 9 },
    { EXPR_STRING, EXPR_NONE, 5,         5, 24 },
    { EXPR_STRING, EXPR_NONE, 6,         5, 31 },
    { EXPR_STRING, EXPR_NONE, 7,         5, 38 },
    { EXPR_NAME,   EXPR_NONE, 8,         5, 45 },
    { EXPR_STRING, EXPR_NONE, 9,         5, 49 },
    { EXPR_LIST,   10,        13,        6, 2 },
    { EXPR_U32,    EXPR_NONE, 11,        6, 3 },
    { EXPR_I32,    EXPR_NONE, 12,        6, 6 },
    { EXPR_F32,    EXPR_NONE, EXPR_NONE, 6, 9 },
    { EXPR_LIST,   EXPR_NONE, EXPR_NONE, 6, 15 },
    { EXPR_NAME,   EXPR_NONE, 15,        7, 1 },
    { EXPR_NAME,   EXPR_NONE, 16,        7, 15 },
    { EXPR_STRING, EXPR_NONE, EXPR_NONE, 7, 16 },
  };
  assert(interpreter.expression_count == sizeof(expected) / sizeof(*expected));
  for (uint32_t i = 0; i < interpreter.expression_count; ++i) {
    assert(expressions[i].kind == expected[i].kind);
    assert(expressions[i].first_child == expected[i].first_child);
    assert(expressions[i].next == expected[i].next);
    const ExpressionSourceLocation *location = get_expression_source_location(&interpreter, i);
    if (mapped) {
      assert(location != NULL);
      assert(location->source_id == 0);
      assert(location->line == expected[i].line);
      assert(location->column == expected[i].column);
      const char *line = source;
      for (uint32_t j = 1; j < expected[i].line; ++j) {
        line = strchr(line, '\n');
        assert(line != NULL);
        ++line;
      }
      assert(location->byte_offset == (size_t)(line - source) + expected[i].column - 1u);
    } else assert(location == NULL);
  }
  assert(get_expression_source_location(&interpreter, interpreter.expression_count) == NULL);

  check_text(&interpreter, 1, "tag", 3);
  check_text(&interpreter, 2, "", 0);
  check_text(&interpreter, 3, "\"\\\n\r\t\0", 6);
  check_text(&interpreter, 4, "A\0B", 3);
  check_text(&interpreter, 5, "A\0C", 3);
  check_text(&interpreter, 6, "A\0B", 3);
  check_text(&interpreter, 7, "tag", 3);
  check_text(&interpreter, 8, "tag", 3);
  check_text(&interpreter, 14, "a", 1);
  check_text(&interpreter, 15, "b", 1);
  check_text(&interpreter, 16, ";#|()|#", 7);

  // Text equality includes bytes beyond embedded NULs, and names share literals.
  assert(interpreter.expression_allocation_count == 8);
  assert(expressions[1].data == expressions[7].data);
  assert(expressions[1].data == expressions[8].data);
  assert(expressions[4].data == expressions[6].data);
  assert(expressions[4].data != expressions[5].data);
  assert(expressions[10].data == 42);
  int32_t signed_value = -7;
  float float_value = 1.25f;
  assert(memcmp(&expressions[11].data, &signed_value, sizeof(signed_value)) == 0);
  assert(memcmp(&expressions[12].data, &float_value, sizeof(float_value)) == 0);

  // Input is length-delimited; an atom may end exactly at EOF without a NUL.
  const char bounded[] = { 'x', 'y' };
  assert(parse_source(&interpreter, bounded, sizeof(bounded), &error));
  assert(interpreter.expression_count == 1);
  assert(expressions[0].kind == EXPR_NAME);
  assert(expressions[0].next == EXPR_NONE);
  check_text(&interpreter, 0, "xy", 2);
  const ExpressionSourceLocation *location = get_expression_source_location(&interpreter, 0);
  if (mapped) {
    assert(location != NULL);
    assert(location->byte_offset == 0);
    assert(location->line == 1);
    assert(location->column == 1);
  } else assert(location == NULL);

  const char *empty_sources[] = { "", " \t\r\n", "; EOF", "#| #| nested |# |#", "#! EOF" };
  for (size_t i = 0; i < sizeof(empty_sources) / sizeof(*empty_sources); ++i) {
    source = empty_sources[i];
    assert(parse_source(&interpreter, source, strlen(source), &error));
    assert(interpreter.expression_count == 0);
    assert(interpreter.expression_allocation_count == 0);
    assert(get_expression_source_location(&interpreter, 0) == NULL);
  }
  clean_expressions(&interpreter);
}

int main(void) {
  check_syntax(true);
  check_syntax(false);
  puts("Parser source syntax tests passed");
  return 0;
}
