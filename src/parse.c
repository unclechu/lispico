/*
  Parser implementation.

  Take a text file and populate `expressions`/`expression_count`
  and `expression_allocations`/`expression_allocation_count`.

  Core grammar:

  program    := expression*
  expression := list | string | number | name
  list       := "(" expression* ")"
  string     := '"' characters '"'
  number     := signed integer | unsigned integer | float
  name       := nonempty atom that is not a number
*/

#define _POSIX_C_SOURCE 200809L
#define PARSE_IMPLEMENTATION

#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "parse-fragment-definitions.h"

// Append a parsed range without introducing an additional expression or scope.
// Empty ranges leave the existing sibling chain unchanged.
static void append_expressions(
  Interpreter *interpreter,
  ParsedExpressions *sequence,
  ParsedExpressions added
) {
  if (added.first == EXPR_NONE) return;

  if (sequence->first == EXPR_NONE)
    sequence->first = added.first;
  else
    interpreter->storage.expressions[sequence->last].next = added.first;

  sequence->last = added.last;
}

// Report parsing failure
static bool parser_fail(Parser *parser, const char *message) {
  if (parser->diagnostic != NULL && !parser->diagnostic->has_location) {
    // Capture the first failure; callers add include sites while unwinding.
    parser->diagnostic->has_location = true;
    snprintf(
      parser->diagnostic->path,
      sizeof(parser->diagnostic->path),
      "%s",
      parser->path != NULL ? parser->path : "/dev/stdin"
    );
    parser->diagnostic->location = (ExpressionSourceLocation) {
      .source_id = parser->source_id,
      .byte_offset = parser->position <= UINT32_MAX ? (uint32_t)parser->position : 0,
      .line = parser->line <= UINT32_MAX ? (uint32_t)parser->line : 0,
      .column = parser->column <= UINT32_MAX ? (uint32_t)parser->column : 0,
    };
  }
  // The structured API returns the message separately from the location.
  // Keep the old location-prefixed text for existing parser API callers.
  if (parser->diagnostic != NULL) {
    snprintf(*parser->error, sizeof(*parser->error), "%s", message);
  } else if (parser->is_included && parser->path != NULL) {
    snprintf(
      *parser->error,
      sizeof(*parser->error),
      "%s:%zu:%zu: %s",
      parser->path,
      parser->line,
      parser->column,
      message
    );
  } else {
    snprintf(
      *parser->error,
      sizeof(*parser->error),
      "%zu:%zu: %s",
      parser->line,
      parser->column,
      message
    );
  }
  return false;
}

// Read current character (or `\0` if it’s the end of input)
static char current_char(const Parser *parser) {
  return parser->position < parser->length ? parser->source[parser->position] : '\0';
}

// Check if the following input starts with specified 2 characters
static bool starts_with(const Parser *parser, char first, char second) {
  return (
    parser->position + 1 < parser->length &&
    parser->source[parser->position] == first &&
    parser->source[parser->position + 1] == second
  );
}

// Move/skip one character forward
static void advance(Parser *parser) {
  if (parser->position == parser->length) return;
  if (parser->source[parser->position] == '\n') {
    parser->line++;
    parser->column = 1;
  } else {
    parser->column++;
  }
  parser->position++;
}

// Skip spacing characters and comments
static bool skip_layout(Parser *parser) {
  for (;;) {
    unsigned char c = (unsigned char)current_char(parser);
    if (parser->position < parser->length && isspace(c)) {
      // Skip spacing character or a line break
      advance(parser);
    }
    // Skip comment till the end of the line
    else if (c == ';') {
      while (parser->position < parser->length && current_char(parser) != '\n')
        advance(parser);
    }
    // Skip block comments
    else if (starts_with(parser, '#', '|')) {
      // Block comments nesting level
      uint32_t nesting = 1;

      // Skip the comment block opening
      advance(parser);
      advance(parser);

      // Until all nested block comments are closed
      while (nesting != 0) {
        if (parser->position == parser->length)
          return parser_fail(parser, "Unterminated block comment");
        // Opening of a nested block comment
        if (starts_with(parser, '#', '|')) {
          if (nesting == UINT32_MAX) return parser_fail(parser, "Block comment nesting too deep");
          nesting++;

          // Skip the comment block opening
          advance(parser);
          advance(parser);
        }
        // Closing
        else if (starts_with(parser, '|', '#')) {
          nesting--;

          // Skip the comment block closing
          advance(parser);
          advance(parser);
        } else {
          // Skip the comment block comment character
          advance(parser);
        }
      }
    } else {
      return true;
    }
  }
}

static bool new_expression(Parser *parser, uint32_t kind, uint32_t *index) {
  Interpreter *interpreter = parser->interpreter;

  if (interpreter->expression_count >= interpreter->storage.expression_capacity)
    return parser_fail(parser, "Expression capacity exceeded");

  *index = interpreter->expression_count;
  interpreter->expression_count++;

  interpreter->storage.expressions[*index] = (Expression) {
    .kind = kind,
    .first_child = EXPR_NONE,
    .next = EXPR_NONE,
  };

  return true;
}

// Allocate a `String` literal and register in `expression_allocations`
static bool allocate_text(Parser *parser, const char *text, size_t length, uint32_t *index) {
  size_t length_bytes = sizeof(char) * (length + 1);

  // Reuse identical immutable strings, including function and variable names.
  for (uint32_t i = 0; i < parser->interpreter->expression_allocation_count; ++i) {
    const ExpressionAllocation *allocation =
      &parser->interpreter->storage.expression_allocations[i];

    if (
      allocation->data != NULL &&
      allocation->element_type == TYPE_STRING &&
      allocation->length == length &&
      // Account for `\0` terminator
      allocation->size == length_bytes &&
      memcmp(allocation->data, text, length_bytes) == 0
    ) {
      *index = i;
      return true; // Found a string match, re-using
    }
  }

  // No such string found in already allocated table, allocating new
  if (!allocate_expression_data(
    parser->interpreter,
    text,
    length_bytes,
    TYPE_STRING,
    (uint32_t)length,
    index
  ))
    return parser_fail(parser, "Unable to allocate expression text");

  return true;
}

static bool parse_expression(Parser *parser, ParsedExpressions *result);
static bool parse_sequence(Parser *parser, bool in_list, ParsedExpressions *result);

// Recursively parse an S-expression list `(…)`
static bool parse_list(Parser *parser, uint32_t *index) {
  // Subtract transparent wrappers from the remaining list nesting allowance.
  if (parser->depth >= (PARSER_MAX_DEPTH - parser->splice_depth))
    return parser_fail(parser, "Maximum nesting depth exceeded");

  if (!new_expression(parser, EXPR_LIST, index)) return false;
  advance(parser); // Skip '('
  parser->depth++;
  ParsedExpressions children = { .first = EXPR_NONE, .last = EXPR_NONE };
  if (!parse_sequence(parser, true, &children)) return false;

  parser->interpreter->storage.expressions[*index].first_child = children.first;
  parser->depth--;
  return true;
}

// Parse a `String` literal
static bool parse_string_text(
  Parser *parser,
  char (*text)[EXPR_TEXT_SIZE],
  size_t *length
) {
  *length = 0;
  advance(parser); // opening quote

  for (;;) {
    if (parser->position == parser->length || current_char(parser) == '\n')
      return parser_fail(parser, "Unterminated string literal");

    char c = current_char(parser);

    // The string literal is closed
    if (c == '"') { advance(parser); break; }

    // Handle escaped characters
    if (c == '\\') {
      advance(parser); // Skip the escaping backslash

      if (parser->position == parser->length)
        return parser_fail(parser, "Unterminated escape sequence");

      switch (current_char(parser)) {
        case '"': c = '"'; break;
        case '\\': c = '\\'; break;
        case 'n': c = '\n'; break;
        case 'r': c = '\r'; break;
        case 't': c = '\t'; break;
        case '0': c = '\0'; break;
        default: return parser_fail(parser, "Unknown string escape sequence");
      }
    }

    // -1 for excluding `\0`
    if (*length >= sizeof(*text) - 1) return parser_fail(parser, "String literal is too long");
    (*text)[*length] = c;
    (*length)++;
    advance(parser); // Skip the already consumed character
  }

  // Terminate the decoded string before storing or using it as a path.
  (*text)[*length] = '\0';
  return true;
}

static bool parse_string(Parser *parser, uint32_t *index) {
  char text[EXPR_TEXT_SIZE] = {0};
  size_t length = 0;
  if (!parse_string_text(parser, &text, &length)) return false;
  if (!new_expression(parser, EXPR_STRING, index)) return false;
  return allocate_text(
    parser,
    text,
    length,
    &parser->interpreter->storage.expressions[*index].data
  );
}

static bool is_atom_delimiter(const Parser *parser) {
  if (parser->position == parser->length) return true;
  unsigned char c = (unsigned char)current_char(parser);
  return (
    isspace(c) ||
    c == '(' ||
    c == ')' ||
    c == '"' ||
    c == ';' ||
    starts_with(parser, '#', '|')
  );
}

static bool parse_number(Parser *parser, String text, uint32_t *index) {
  Value number = {0};

  switch (parse_number_text(text, TYPE_VOID, &number)) {
    case NUMBER_PARSE_OK: break;
    case NUMBER_PARSE_INVALID: return parser_fail(parser, "Invalid numeric literal");
    case NUMBER_PARSE_INVALID_EXPONENT: return parser_fail(parser, "Invalid numeric exponent");
    case NUMBER_PARSE_OUT_OF_RANGE:
      return parser_fail(
        parser,
        strpbrk(text.data, ".eE") ? "Float literal out of range" :
        text.data[0] == '-' ? "i32 literal out of range" :
        "u32 literal out of range"
      );
    case NUMBER_PARSE_TOO_LONG: return parser_fail(parser, "Numeric literal too long");
    default: return parser_fail(parser, "Unknown numeric parsing error");
  }

  uint32_t kind;
  uint32_t data;

  switch (number.type) {
    case TYPE_U32:
      kind = EXPR_U32;
      data = number.as.u32;
      break;
    case TYPE_I32:
      kind = EXPR_I32;
      memcpy(&data, &number.as.i32, sizeof(data));
      break;
    case TYPE_F32:
      kind = EXPR_F32;
      memcpy(&data, &number.as.f32, sizeof(data));
      break;
    default:
      return parser_fail(parser, "Unexpected parsed numeric type");
  }

  if (!new_expression(parser, kind, index)) return false;
  parser->interpreter->storage.expressions[*index].data = data;

  return true;
}

// Parse an atom (see `is_atom_delimiter`)
static bool parse_atom(Parser *parser, uint32_t *index) {
  char text[EXPR_TEXT_SIZE] = {0};
  size_t length = 0;

  // Skip delimeters
  while (!is_atom_delimiter(parser)) {
    if (length >= sizeof(text) - 1) return parser_fail(parser, "Atom too long");
    text[length] = current_char(parser);
    length++;
    advance(parser);
  }

  if (length == 0) return parser_fail(parser, "Expected an expression");
  text[length] = '\0';

  String atom = {
    .data = text,
    .length = length,
    .base = text,
    .immutable_ref = false,
    .nul_terminated = true,
  };

  if (is_number_start(atom)) return parse_number(parser, atom, index);

  if (length >= SYMBOL_NAME_SIZE) return parser_fail(parser, "Name exceeds SYMBOL_NAME_SIZE");

  if (!new_expression(parser, EXPR_NAME, index)) return false;

  return allocate_text(
    parser,
    text,
    length,
    &parser->interpreter->storage.expressions[*index].data
  );
}

// Recognize the compact set of parse-time forms from their opening atom,
// without allocating an expression. Inspect the atom once per expression;
// the normal parser handles every other form unchanged.
typedef enum {
  PARSE_TIME_NONE = 0,
  PARSE_TIME_INCLUDE,
  PARSE_TIME_INSTRUCTION,
  PARSE_TIME_DEFINE,
  PARSE_TIME_UNDEFINE,
  PARSE_TIME_WHEN_DEFINED,
  PARSE_TIME_WHEN_NOT_DEFINED,
  PARSE_TIME_MACRO,
  PARSE_TIME_EXPAND_MACRO,
  PARSE_TIME_ERROR,
  PARSE_TIME_MACRO_ASSERT,
  PARSE_TIME_MACRO_DEFER,
  PARSE_TIME_MACRO_IF,
  PARSE_TIME_MACRO_REPEAT,
  PARSE_TIME_MACRO_WHILE,
  PARSE_TIME_SEQ,
  PARSE_TIME_LITERAL_FUNCTION,
} ParseTimeForm;

static ParseTimeForm detect_parse_time_form(Parser *parser) {
  if (current_char(parser) != '(') return PARSE_TIME_NONE;

  Parser probe = *parser;
  advance(&probe);
  if (!skip_layout(&probe)) return PARSE_TIME_NONE;

  size_t start = probe.position;
  while (!is_atom_delimiter(&probe)) advance(&probe);
  size_t length = probe.position - start;
  const char *name = probe.source + start;

  // -1 in conditions is for excluding `\0` coming implicitly from C string literal.
  if (length == (sizeof("seq") - 1u) && memcmp(name, "seq", length) == 0)
    return PARSE_TIME_SEQ;
  if (length == (sizeof("error") - 1u) && memcmp(name, "error", length) == 0)
    return PARSE_TIME_ERROR;
  if (
    length == (sizeof("macro-assert") - 1u) &&
    memcmp(name, "macro-assert", length) == 0
  ) return PARSE_TIME_MACRO_ASSERT;
  if (
    length == (sizeof("macro-defer") - 1u) &&
    memcmp(name, "macro-defer", length) == 0
  ) return PARSE_TIME_MACRO_DEFER;
  if (
    length == (sizeof("macro-if") - 1u) &&
    memcmp(name, "macro-if", length) == 0
  ) return PARSE_TIME_MACRO_IF;
  if (
    length == (sizeof("macro-repeat") - 1u) &&
    memcmp(name, "macro-repeat", length) == 0
  ) return PARSE_TIME_MACRO_REPEAT;
  if (
    length == (sizeof("macro-while") - 1u) &&
    memcmp(name, "macro-while", length) == 0
  ) return PARSE_TIME_MACRO_WHILE;
  if (
    (length == (sizeof("macro-stringify") - 1u) && memcmp(name, "macro-stringify", length) == 0) ||
    (length == (sizeof("macro-show") - 1u) && memcmp(name, "macro-show", length) == 0) ||
    (length == (sizeof("macro-type") - 1u) && memcmp(name, "macro-type", length) == 0) ||
    (length == (sizeof("macro-str") - 1u) && memcmp(name, "macro-str", length) == 0) ||
    (
      length == (sizeof("macro-str-len") - 1u) &&
      memcmp(name, "macro-str-len", length) == 0
    ) ||
    (
      length == (sizeof("macro-str-size") - 1u) &&
      memcmp(name, "macro-str-size", length) == 0
    ) ||
    (
      length == (sizeof("macro-str-char") - 1u) &&
      memcmp(name, "macro-str-char", length) == 0
    ) ||
    (length == (sizeof("macro-get") - 1u) && memcmp(name, "macro-get", length) == 0) ||
    (
      length == (sizeof("macro-type-is") - 1u) &&
      memcmp(name, "macro-type-is", length) == 0
    ) ||
    (
      length == (sizeof("macro-type-is-not") - 1u) &&
      memcmp(name, "macro-type-is-not", length) == 0
    ) ||
    (
      length == (sizeof("macro-is-defined") - 1u) &&
      memcmp(name, "macro-is-defined", length) == 0
    ) ||
    (
      length == (sizeof("macro-not-defined") - 1u) &&
      memcmp(name, "macro-not-defined", length) == 0
    ) ||
    (
      length == (sizeof("macro-env-var-has") - 1u) &&
      memcmp(name, "macro-env-var-has", length) == 0
    ) ||
    (
      length == (sizeof("macro-env-var-read") - 1u) &&
      memcmp(name, "macro-env-var-read", length) == 0
    ) ||
    (length == (sizeof("descend") - 1u) && memcmp(name, "descend", length) == 0)
  ) return PARSE_TIME_LITERAL_FUNCTION;
  if (length == (sizeof("macro") - 1u) && memcmp(name, "macro", length) == 0)
    return PARSE_TIME_MACRO;
  if (length == (sizeof("expand-macro") - 1u) && memcmp(name, "expand-macro", length) == 0)
    return PARSE_TIME_EXPAND_MACRO;
  if (length == (sizeof("instruction") - 1u) && memcmp(name, "instruction", length) == 0)
    return PARSE_TIME_INSTRUCTION;
  if (length == (sizeof("define") - 1u) && memcmp(name, "define", length) == 0)
    return PARSE_TIME_DEFINE;
  if (length == (sizeof("undefine") - 1u) && memcmp(name, "undefine", length) == 0)
    return PARSE_TIME_UNDEFINE;
  if (length == (sizeof("when-defined") - 1u) && memcmp(name, "when-defined", length) == 0)
    return PARSE_TIME_WHEN_DEFINED;
  if (length == (sizeof("when-not-defined") - 1u) && memcmp(name, "when-not-defined", length) == 0)
    return PARSE_TIME_WHEN_NOT_DEFINED;
  if (
    parser->includes != NULL &&
    length == (sizeof("include") - 1u) &&
    memcmp(name, "include", length) == 0
  )
    return PARSE_TIME_INCLUDE;

  return PARSE_TIME_NONE;
}

#include "parse-fragment-compile-time.h"

// Parse a literal argument directly into metadata, without touching the
// expression table or its allocation tracking. Strings own separate storage.
static bool parse_instruction_arg(Parser *parser, ProgramMetadataArg *arg) {
  char text[EXPR_TEXT_SIZE] = {'\0'};
  size_t length = 0;

  if (current_char(parser) == '"') {
    if (!parse_string_text(parser, &text, &length)) return false;

    char *data = malloc(length + 1u); // +1 for `\0`
    if (data == NULL)
      return parser_fail(parser, "Unable to allocate instruction string argument");
    memcpy(data, text, length + 1u); // +1 to also copy `\0`
    arg->value = (Value) {
      .type = TYPE_STRING,
      .as.string = {
        .data = data,
        .base = data,
        .length = length,
        .immutable_ref = true,
        .nul_terminated = true,
      },
    };
    return true;
  }

  if (current_char(parser) == '(' || current_char(parser) == ')')
    return parser_fail(parser, "(instruction) arguments must be literal strings or numbers");

  while (!is_atom_delimiter(parser)) {
    if (length >= sizeof(text) - 1u) // -1 becuause 1 byte is reserved for final `\0`
      return parser_fail(parser, "Instruction argument is too long");
    text[length] = current_char(parser);
    length++;
    advance(parser);
  }
  if (length == 0)
    return parser_fail(parser, "(instruction) arguments must be literal strings or numbers");
  text[length] = '\0';

  String atom = {
    .data = text,
    .base = text,
    .length = length,
    .nul_terminated = true,
  };
  if (!is_number_start(atom))
    return parser_fail(parser, "(instruction) arguments must be literal strings or numbers");

  Value number = {0};
  switch (parse_number_text(atom, TYPE_VOID, &number)) {
    case NUMBER_PARSE_OK:
      break;
    case NUMBER_PARSE_INVALID:
      return parser_fail(parser, "Invalid instruction numeric literal");
    case NUMBER_PARSE_INVALID_EXPONENT:
      return parser_fail(parser, "Invalid instruction numeric exponent");
    case NUMBER_PARSE_OUT_OF_RANGE:
      return parser_fail(parser, "Instruction numeric literal out of range");
    case NUMBER_PARSE_TOO_LONG:
      return parser_fail(parser, "Instruction numeric literal too long");
    default:
      return parser_fail(parser, "Unknown instruction numeric parsing error");
  }
  arg->value = number;
  return true;
}

// Register the currently parsed file as include-once by device and inode.
// The directive takes effect immediately, including for recursive includes.
static bool register_include_once(Parser *parser) {
  if (parser->includes == NULL || parser->includes->active == NULL) return true;

  const IncludeFrame *file = parser->includes->active;
  IncludeOnceEntry *entry = *parser->include_once_entries;
  while (entry != NULL) {
    if (entry->device == file->device && entry->inode == file->inode)
      return true;
    entry = entry->next;
  }

  entry = malloc(sizeof(*entry));
  if (entry == NULL)
    return parser_fail(parser, "Unable to allocate include-once file identity");

  // Constructing a FILO stack linked-list chain.
  *entry = (IncludeOnceEntry) {
    .device = file->device,
    .inode = file->inode,
    .next = *parser->include_once_entries,
  };
  *parser->include_once_entries = entry;

  return true;
}

// Collect a generic instruction in encounter order. The host, not the parser,
// interprets its name and typed arguments. All partial storage is retained in
// the temporary metadata container and freed if parsing later fails.
static bool parse_instruction(Parser *parser, ParsedExpressions *result) {
  size_t start_position = parser->position;
  size_t start_line = parser->line;
  size_t start_column = parser->column;

  advance(parser); // `(`
  if (!skip_layout(parser)) return false;
  const char keyword[] = "instruction";
  // -1 to exclude `\0` coming from C string literal
  for (size_t i = 0; i < sizeof(keyword) - 1u; ++i) advance(parser);
  if (!skip_layout(parser)) return false;

  if (current_char(parser) != '"')
    return parser_fail(parser, "(instruction) expects a literal string name");

  char name[EXPR_TEXT_SIZE] = {'\0'};
  size_t name_length = 0;
  if (!parse_string_text(parser, &name, &name_length)) return false;
  if (name_length == 0 || strlen(name) != name_length)
    return parser_fail(parser, "(instruction) name must be nonempty and contain no null bytes");

  ProgramMetadata *metadata = parser->metadata;
  if (metadata->instructions_count == SIZE_MAX)
    return parser_fail(parser, "Too many program instructions");

  ProgramInstruction *instruction = malloc(sizeof(*instruction));
  if (instruction == NULL)
    return parser_fail(parser, "Unable to allocate program instruction");
  *instruction = (ProgramInstruction) {0};

  // Link immediately so parsing failure cleanup can release partial data.
  if (metadata->instructions_tail == NULL)
    metadata->instructions = instruction;
  else
    metadata->instructions_tail->next = instruction;
  metadata->instructions_tail = instruction;
  metadata->instructions_count++;

  // Register instruction name.
  instruction->name = malloc(name_length + 1u); // +1 for `\0`
  if (instruction->name == NULL)
    return parser_fail(parser, "Unable to allocate instruction name");
  memcpy(instruction->name, name, name_length + 1u); // +1 to copy `\0`

  // If source mapping is enabled add source location information.
  if (parser->interpreter->storage.expression_source_locations != NULL) {
    instruction->has_source_location = true;
    instruction->source_location = (ExpressionSourceLocation) {
      .source_id = parser->source_id,
      .byte_offset = (uint32_t)start_position,
      .line = (uint32_t)start_line,
      .column = (uint32_t)start_column,
    };
  }

  // Collect instruction arguments.
  for (;;) {
    if (!skip_layout(parser)) return false;
    if (parser->position >= parser->length)
      return parser_fail(parser, "Unterminated (instruction) list");
    if (current_char(parser) == ')') {
      advance(parser);

      // The parser interprets include-once, but still retains the complete
      // instruction in host-facing metadata like every other instruction.
      if (strcmp(instruction->name, "include-once") == 0) {
        if (instruction->argc != 0)
          return parser_fail(parser, "(instruction \"include-once\") takes no arguments");
        if (parser->depth != parser->file_base_depth || parser->has_source_expressions)
          return parser_fail(
            parser,
            "(instruction \"include-once\") must precede source expressions "
            "and includes at file top level"
          );
        if (!register_include_once(parser)) return false;
      }

      *result = (ParsedExpressions) { .first = EXPR_NONE, .last = EXPR_NONE };
      return true;
    }

    if (instruction->argc == SIZE_MAX)
      return parser_fail(parser, "Too many instruction arguments");

    ProgramMetadataArg *arg = malloc(sizeof(*arg));
    if (arg == NULL)
      return parser_fail(parser, "Unable to allocate instruction argument");
    *arg = (ProgramMetadataArg) {0};

    // Link before parsing the value so cleanup also handles partial arguments.
    if (instruction->args_tail == NULL)
      instruction->args = arg;
    else
      instruction->args_tail->next = arg;
    instruction->args_tail = arg;
    instruction->argc++;
    if (!parse_instruction_arg(parser, arg)) return false;
  }
}

// Skip an excluded body lexically, without parsing or executing any of its
// operations. Count parentheses while respecting strings and both comment
// forms; discarded branches cannot include files or declare instructions.
static bool skip_excluded_condition(Parser *parser) {
  uint32_t nesting = 1;
  while (nesting > 0) {
    if (!skip_layout(parser)) return false;
    if (parser->position >= parser->length)
      return parser_fail(parser, "Unterminated compile-time condition");

    char c = current_char(parser);
    if (c == '"') {
      advance(parser);
      bool escaped = false;
      bool terminated = false;
      while (parser->position < parser->length) {
        c = current_char(parser);
        if (c == '\n')
          return parser_fail(parser, "Unterminated string in excluded condition");
        advance(parser);
        if (escaped) {
          escaped = false;
        } else if (c == '\\') {
          escaped = true;
        } else if (c == '"') {
          terminated = true;
          break;
        }
      }
      if (!terminated)
        return parser_fail(parser, "Unterminated string in excluded condition");
      continue;
    }

    if (c == '(') {
      if (nesting == UINT32_MAX)
        return parser_fail(parser, "Maximum excluded condition nesting exceeded");
      nesting++;
    } else if (c == ')') {
      nesting--;
    }
    advance(parser);
  }
  return true;
}

// Parse `(seq …)` directly into the surrounding expression list. There is
// no need to allocate a wrapper expression or a temporary macro syntax tree.
// Track the source nesting separately so `include-once` placement and runtime
// scopes are unaffected, while deeply nested splices remain bounded.
static bool parse_seq(Parser *parser, ParsedExpressions *result) {
  if (parser->depth >= (PARSER_MAX_DEPTH - parser->splice_depth))
    return parser_fail(parser, "Maximum nesting depth exceeded");

  advance(parser); // Skip `(`.
  if (!skip_layout(parser)) return false;
  // The caller has already recognized the complete `seq` keyword.
  // -1 excludes the terminating NUL byte of the C string literal.
  for (size_t i = 0; i < (sizeof("seq") - 1u); ++i) advance(parser);

  parser->splice_depth++;
  bool success = parse_sequence(parser, true, result);
  parser->splice_depth--;
  return success;
}

// A selected condition contributes its body directly as siblings; no
// expression node or implicit (do) scope is introduced. Excluded contents
// are skipped without processing any nested parse-time operations.
static bool parse_condition(Parser *parser, ParsedExpressions *result, bool defined_case) {
  if (parser->depth >= (PARSER_MAX_DEPTH - parser->splice_depth))
    return parser_fail(parser, "Maximum nesting depth exceeded");

  advance(parser); // `(`
  if (!skip_layout(parser)) return false;
  const char *keyword = defined_case ? "when-defined" : "when-not-defined";
  size_t keyword_length = strlen(keyword);
  for (size_t i = 0; i < keyword_length; ++i) advance(parser);
  if (!skip_layout(parser)) return false;

  if (current_char(parser) != '"')
    return parser_fail(parser, "Compile-time condition expects a literal string flag name");

  char name[EXPR_TEXT_SIZE] = {'\0'};
  size_t name_length = 0;
  if (!parse_string_text(parser, &name, &name_length)) return false;
  if (name_length == 0 || strlen(name) != name_length)
    return parser_fail(parser, "Compile-time flag name must be nonempty and contain no null bytes");

  if (!skip_layout(parser)) return false;

  if (flag_is_defined(parser, name) != defined_case) {
    if (!skip_excluded_condition(parser)) return false;
    *result = (ParsedExpressions) { .first = EXPR_NONE, .last = EXPR_NONE };
    return true;
  }

  // The condition itself is transparent to runtime scopes and to the
  // file-top-level include-once placement rule, but still limits nesting.
  parser->splice_depth++;
  bool parsed = parse_sequence(parser, true, result);
  parser->splice_depth--;
  return parsed;
}

#include "parse-fragment-macros.h"

static bool include_fail_at(
  Parser *parser,
  size_t position,
  size_t line,
  size_t column,
  const char *message
) {
  Parser location = *parser;
  location.position = position;
  location.line = line;
  location.column = column;
  return parser_fail(&location, message);
}

// Preserve the path used to reach the containing file. Do not canonicalize:
// filesystem identity, not pathname spelling, is used to detect cycles.
//
// Construct an included file’s path relative to the containing source file.
// Absolute paths are used unchanged. If the source has no directory component
// (or comes from stdin), relative paths resolve from the current working
// directory.
//
// For example:
//   parser->path = "/home/user/scripts/main.lisp"
//   name         = "../lib/settings.lisp"
//
// The directory prefix is everything in `parser->path` up to and including
// its last `/` character, excluding the source file’s own name:
//
//   directory prefix = "/home/user/scripts/"
//   directory_length = 19 // Includes the trailing `/`.
//
// The included file’s name is counted separately:
//
//   name_length = 20  // Length of `../lib/settings.lisp`, excluding `\0`.
//
// The total allocation includes both lengths and one additional byte
// for the terminating `\0`:
//
//   Allocated bytes = 19 + 20 + 1 = 40
//
// The resulting path is:
//   /home/user/scripts/../lib/settings.lisp
static char* include_path(const Parser *parser, const char *name) {
  size_t name_length = strlen(name);
  size_t directory_length = 0;

  // Relative includes use the directory containing the current source file.
  // Absolute paths already identify their location and need no prefix.
  if (name[0] != '/' && parser->path != NULL) {
    // Find the last separator to exclude the source file’s own name.
    const char *separator = strrchr(parser->path, '/');

    // Include the separator itself (+1), so appending the included file’s
    // name produces a valid path without adding another `/`.
    if (separator != NULL) directory_length = (size_t)(separator - parser->path) + 1;
  }

  // Reserve space for the directory prefix, file name, and terminating `\0`.
  // Subtract the name length and 1 first to prevent size_t overflow.
  if (directory_length > (SIZE_MAX - name_length - 1)) return NULL;

  // The extra byte (+1) stores the terminating `\0`.
  char *path = malloc(directory_length + name_length + 1);
  if (path == NULL) return NULL;

  // Copy the containing directory, including its trailing `/`.
  if (directory_length != 0) memcpy(path, parser->path, directory_length);

  // Append the included file’s name and its terminating `\0` (+1).
  // With no directory prefix, this copies the name unchanged.
  memcpy(path + directory_length, name, name_length + 1);

  return path;
}

// Parse an included source directly into the same expression and allocation
// tables. An included source never creates a wrapper list or a new `(do)`.
static bool parse_include(Parser *parser, ParsedExpressions *result) {
  size_t include_position = parser->position;
  size_t include_line = parser->line;
  size_t include_column = parser->column;

  advance(parser); // `(`
  if (!skip_layout(parser)) return false;

  const char keyword[] = "include";
  // Skip the `keyword`
  for (size_t i = 0; i < sizeof(keyword) - 1; ++i) advance(parser);

  if (!skip_layout(parser)) return false;

  if (current_char(parser) != '"')
    return parser_fail(parser, "(include) expects one literal string path");

  char name[EXPR_TEXT_SIZE] = {0};
  size_t name_length = 0;
  if (!parse_string_text(parser, &name, &name_length)) return false;
  if (name_length == 0 || strlen(name) != name_length)
    return parser_fail(parser, "(include) path must be nonempty and contain no null bytes");

  if (!skip_layout(parser)) return false;

  if (current_char(parser) != ')')
    return parser_fail(parser, "(include) expects exactly one literal string path");
  advance(parser); // `)`

  return parse_include_file(
    parser,
    name,
    include_position,
    include_line,
    include_column,
    result
  );
}

static bool parse_include_file(
  Parser *parser,
  const char *name,
  size_t include_position,
  size_t include_line,
  size_t include_column,
  ParsedExpressions *result
) {
  char *path = include_path(parser, name);
  if (path == NULL) return parser_fail(parser, "Unable to allocate include path");

  char message[ERR_MSG_SIZE] = {0};
  FILE *file = fopen(path, "rb");
  if (file == NULL) {
    snprintf(message, sizeof(message), "Unable to open include “%s”: %s", path, strerror(errno));
    goto fail;
  }

  struct stat info = {0};
  if (fstat(fileno(file), &info) != 0) {
    snprintf(message, sizeof(message), "Unable to stat include “%s”: %s", path, strerror(errno));
    goto close_fail;
  }

  // An opted-in file is skipped even if it is active in the include chain.
  // Check before circular-include detection, and do not register a new source
  // occurrence or collect its instructions again.
  IncludeOnceEntry *entry = *parser->include_once_entries;
  while (entry != NULL) {
    if (entry->device == info.st_dev && entry->inode == info.st_ino) {
      fclose(file);
      wipe_memory(path, strlen(path) + 1u); // +1 for `\0`
      free(path);
      *result = (ParsedExpressions) { .first = EXPR_NONE, .last = EXPR_NONE };
      return true;
    }
    entry = entry->next;
  }

  // Detect circular includes.
  for (
    const IncludeFrame *frame = parser->includes->active;
    frame != NULL;
    frame = frame->previous
  ) {
    if (frame->device == info.st_dev && frame->inode == info.st_ino) {
      snprintf(message, sizeof(message), "Circular include: “%s”", path);
      goto close_fail;
    }
  }

  // Allocate included source string (+1 for the `\0`).
  char *source = malloc(SOURCE_CAPACITY + 1);
  if (source == NULL) {
    snprintf(message, sizeof(message), "Unable to allocate include source buffer");
    goto close_fail;
  }

  // Read the included source.
  size_t length = fread(source, 1, SOURCE_CAPACITY, file);
  if (ferror(file)) {
    snprintf(message, sizeof(message), "Unable to read include “%s”", path);
    goto source_fail;
  }

  // Detect too big included source file.
  if (length >= SOURCE_CAPACITY) {
    if (fgetc(file) != EOF) {
      snprintf(message, sizeof(message), "Include exceeds SOURCE_CAPACITY: “%s”", path);
      goto source_fail;
    }
    if (ferror(file)) {
      snprintf(message, sizeof(message), "Unable to read include “%s”", path);
      goto source_fail;
    }
  }

  source[length] = '\0';

  // Source files are not allowed to contain `\0`.
  if (memchr(source, '\0', length) != NULL) {
    snprintf(message, sizeof(message), "Include contains a null byte: “%s”", path);
    goto source_fail;
  }

  // Close the included source file.
  fclose(file);

  // If source mapping is enabled then register the included source in the source registry.
  uint32_t source_id = 0;
  bool retain_source = parser->interpreter->storage.expression_source_locations != NULL;
  if (retain_source) {
    if (
      parser->includes->registry == NULL ||
      !register_owned_source_file(
        parser->includes->registry,
        path,
        source,
        length,
        &source_id
      )
    ) {
      snprintf(message, sizeof(message), "Unable to register include source “%s”", path);
      goto buffer_fail;
    }
  }

  if (retain_source) {
    ExpressionSourceLocation site = {
      .source_id = parser->source_id,
      .byte_offset = (uint32_t)include_position,
      .line = (uint32_t)include_line,
      .column = (uint32_t)include_column,
    };
    // The parent was registered before its included child.
    if (!set_source_include_location(parser->includes->registry, source_id, site)) {
      return include_fail_at(
        parser,
        include_position,
        include_line,
        include_column,
        "Unable to record include source location"
      );
    }
  }

  IncludeFrame frame = {
    .device = info.st_dev,
    .inode = info.st_ino,
    .previous = parser->includes->active,
  };
  IncludeContext context = {
    .registry = parser->includes->registry,
    .active = &frame,
  };
  Parser included = {
    .interpreter = parser->interpreter,
    .source = source,
    .length = length,
    .path = path,
    .is_included = true,
    .source_id = source_id,
    .includes = &context,
    .metadata = parser->metadata,
    .macros = parser->macros,
    .active_macro = parser->active_macro,
    .definitions = parser->definitions,
    .splice_depth = parser->splice_depth,
    .include_once_entries = parser->include_once_entries,
    .file_base_depth = parser->depth,
    .line = 1,
    .column = 1,
    .depth = parser->depth,
    .error = parser->error,
    .diagnostic = parser->diagnostic,
  };

  // An included script can have its own shebang, just like a main script.
  if (starts_with(&included, '#', '!')) {
    while (included.position < included.length && current_char(&included) != '\n')
      advance(&included);
  }

  // Parse the included source.
  bool success = parse_sequence(&included, false, result);

  // Build the trace from the innermost include site outward, before releasing
  // the child’s source and pathname. This needs no expression source map.
  // Keep only complete trace lines; flag omitted ancestors instead of silently
  // returning a partial line when the diagnostic buffer is exhausted.
  if (!success && parser->diagnostic != NULL) {
    ParseDiagnostic *diagnostic = parser->diagnostic;
    if (!diagnostic->include_trace_truncated) {
      size_t used = strlen(diagnostic->include_trace);
      int written = snprintf(
        diagnostic->include_trace + used,
        sizeof(diagnostic->include_trace) - used,
        "Included from %s:%zu:%zu\n",
        parser->path != NULL ? parser->path : "/dev/stdin",
        include_line,
        include_column
      );
      if (written < 0 || (size_t)written >= sizeof(diagnostic->include_trace) - used) {
        diagnostic->include_trace[used] = '\0';
        diagnostic->include_trace_truncated = true;
      }
    }
  }

  // If source mapping is disabled then wipe the source from memory.
  if (!retain_source) {
    wipe_memory(source, length + 1);
    free(source);
    wipe_memory(path, strlen(path) + 1);
    free(path);
  }

  return success;

  source_fail:
    wipe_memory(source, length);
    free(source);
    goto close_fail;

  close_fail:
    fclose(file);
    goto fail;

  fail:
    include_fail_at(parser, include_position, include_line, include_column, message);
    wipe_memory(path, strlen(path) + 1);
    free(path);
    return false;

  buffer_fail:
    wipe_memory(source, length + 1);
    free(source);
    goto fail;
}

// Parse an expression into a sibling range. Ordinary expressions contribute
// one node; a parse-time include contributes zero or more.
static bool parse_expression(Parser *parser, ParsedExpressions *result) {
  if (!skip_layout(parser)) return false;

  // Capture the start before parsing consumes the expression’s source text.
  if (
    parser->interpreter->storage.expression_source_locations != NULL &&
    (
      parser->position > UINT32_MAX ||
      parser->line > UINT32_MAX ||
      parser->column > UINT32_MAX
    )
  )
    return parser_fail(parser, "Source location exceeds UINT32_MAX");

  uint32_t byte_offset = (uint32_t)parser->position;
  uint32_t line = (uint32_t)parser->line;
  uint32_t column = (uint32_t)parser->column;

  // Instructions, flag definitions and diagnostic forms do not count as source expressions.
  // Ordinary expressions and includes prevent a later include-once declaration
  // in this source file.
  switch (detect_parse_time_form(parser)) {
    case PARSE_TIME_SEQ:
      return parse_seq(parser, result);
    case PARSE_TIME_LITERAL_FUNCTION:
      parser->has_source_expressions = true;
      return parse_literal_form(parser, result);
    case PARSE_TIME_ERROR:
    case PARSE_TIME_MACRO_ASSERT:
    case PARSE_TIME_MACRO_DEFER:
    case PARSE_TIME_MACRO_IF:
    case PARSE_TIME_MACRO_REPEAT:
    case PARSE_TIME_MACRO_WHILE:
      return parse_literal_form(parser, result);
    case PARSE_TIME_MACRO:
      return parse_macro_definition(parser, result);
    case PARSE_TIME_EXPAND_MACRO:
      parser->has_source_expressions = true;
      return parse_macro_expansion(parser, result);
    case PARSE_TIME_INSTRUCTION:
      return parse_instruction(parser, result);
    case PARSE_TIME_DEFINE:
    case PARSE_TIME_UNDEFINE:
      return parse_literal_form(parser, result);
    case PARSE_TIME_WHEN_DEFINED:
      return parse_condition(parser, result, true);
    case PARSE_TIME_WHEN_NOT_DEFINED:
      return parse_condition(parser, result, false);
    case PARSE_TIME_INCLUDE:
      parser->has_source_expressions = true;
      return parse_include(parser, result);
    case PARSE_TIME_NONE:
      break;
  }
  parser->has_source_expressions = true;

  uint32_t index = EXPR_NONE;
  bool parsed = false;
  switch (current_char(parser)) {
    case '(': parsed = parse_list(parser, &index); break;
    case '"': parsed = parse_string(parser, &index); break;
    case ')': return parser_fail(parser, "Unexpected ')'");
    case '\0':
      if (parser->position >= parser->length) return parser_fail(parser, "Expected an expression");
      parsed = parse_atom(parser, &index);
      break;
    default: parsed = parse_atom(parser, &index); break;
  }
  if (!parsed) return false;

  *result = (ParsedExpressions) { .first = index, .last = index };

  // A NULL map disables location tracking without changing expression storage.
  if (parser->interpreter->storage.expression_source_locations != NULL) {
    parser->interpreter->storage.expression_source_locations[index] =
      (ExpressionSourceLocation) {
        .source_id = parser->source_id,
        .byte_offset = byte_offset,
        .line = line,
        .column = column,
      };
    if (
      parser->active_macro != NULL &&
      parser->active_macro->trace != NULL &&
      parser->includes != NULL &&
      parser->includes->registry != NULL
    ) {
      if (!set_expression_macro_trace(
        parser->includes->registry,
        index,
        parser->active_macro->trace
      )) return parser_fail(parser, "Unable to record macro expression trace");
    }
  }

  return true;
}

// Parse a sequence at the program root or inside a list. Each member can
// contribute an empty, single-expression, or multi-expression sibling range.
// A list consumes its closing `)`; the program root ends at end of input.
static bool parse_sequence(Parser *parser, bool in_list, ParsedExpressions *result) {
  *result = (ParsedExpressions) { .first = EXPR_NONE, .last = EXPR_NONE };

  for (;;) {
    if (!skip_layout(parser)) return false;

    if (parser->position == parser->length) {
      if (in_list) return parser_fail(parser, "Unterminated list");
      return true;
    }

    if (in_list && current_char(parser) == ')') {
      advance(parser); // The list is closed, sequence is parsed successfully
      return true;
    }

    ParsedExpressions member = { .first = EXPR_NONE, .last = EXPR_NONE };
    if (!parse_expression(parser, &member)) return false;
    append_expressions(parser->interpreter, result, member);
  }
}

// Parse expressions from a source, resetting all expression storage before
// starting. The include context is independent of optional source mapping.
static bool parse_source_impl(
  Interpreter *interpreter,
  const char *source,
  size_t length,
  const char *path,
  IncludeContext *includes,
  ProgramMetadata *metadata,
  const ParseTimeDefinition *definitions,
  char (*error)[ERR_MSG_SIZE],
  ParseDiagnostic *diagnostic
) {
  if (error == NULL) return false;
  (*error)[0] = '\0';
  if (diagnostic != NULL) *diagnostic = (ParseDiagnostic) {0};
  if (metadata != NULL) free_program_metadata(metadata);
  ProgramMetadata collected = {0};
  IncludeOnceEntry *include_once_entries = NULL;
  MacroContext macros = {0};
  ParseTimeDefinitionContext flags = { .host = definitions };

  if (
    interpreter == NULL ||
    !interpreter->configured ||
    interpreter->storage.expressions == NULL ||
    interpreter->storage.expression_allocations == NULL
  ) {
    snprintf(*error, sizeof(*error), "Interpreter storage is not configured");
    return false;
  }

  clean_expressions(interpreter);
  if (includes != NULL && includes->registry != NULL)
    reset_macro_expansion_traces(includes->registry);

  if (source != NULL && memchr(source, '\0', length) != NULL) {
    snprintf(*error, sizeof(*error), "Source contains a null byte");
    return false;
  }
  if (source == NULL && length != 0) {
    snprintf(*error, sizeof(*error), "Source pointer is NULL");
    return false;
  }
  if (
    includes != NULL &&
    interpreter->storage.expression_source_locations != NULL &&
    (
      includes->registry == NULL ||
      get_source_file(includes->registry, 0) == NULL
    )
  ) {
    snprintf(*error, sizeof(*error), "Main source is not registered for source mapping");
    return false;
  }

  Parser parser = {
    .interpreter = interpreter,
    .source = source,
    .length = length,
    .path = path,
    .includes = includes,
    .metadata = &collected,
    .macros = &macros,
    .definitions = &flags,
    .include_once_entries = &include_once_entries,
    .line = 1,
    .column = 1,
    .error = error,
    .diagnostic = diagnostic,
  };
  if (starts_with(&parser, '#', '!')) {
    while (parser.position < parser.length && current_char(&parser) != '\n')
      advance(&parser);
  }

  ParsedExpressions expressions = { .first = EXPR_NONE, .last = EXPR_NONE };
  bool success = parse_sequence(&parser, false, &expressions);

  // Include-once identities belong to one parse, not to the interpreter or
  // the retained source registry. Release them on success and failure.
  IncludeOnceEntry *entry = include_once_entries;
  while (entry != NULL) {
    IncludeOnceEntry *next = entry->next;
    wipe_memory(entry, sizeof(*entry));
    free(entry);
    entry = next;
  }

  free_macro_context(&macros);
  free_source_definitions(&flags);

  if (!success) {
    clean_expressions(interpreter);
    free_program_metadata(&collected);
    return false;
  }
  if (metadata != NULL) *metadata = collected;
  else free_program_metadata(&collected);
  return true;
}

bool parse_source(
  Interpreter *interpreter,
  const char *source,
  size_t length,
  char (*error)[ERR_MSG_SIZE]
) {
  return parse_source_impl(interpreter, source, length, NULL, NULL, NULL, NULL, error, NULL);
}

bool parse_source_with_includes_diagnostic(
  Interpreter *interpreter,
  const char *source,
  size_t length,
  const char *source_path,
  SourceRegistry *registry,
  char (*error)[ERR_MSG_SIZE],
  ParseDiagnostic *diagnostic
) {
  return parse_source_with_includes_diagnostic_metadata_definitions(
    interpreter,
    source,
    length,
    source_path,
    registry,
    NULL, // Parse-time definitions
    NULL, // Program metadata
    error,
    diagnostic
  );
}

bool parse_source_with_includes(
  Interpreter *interpreter,
  const char *source,
  size_t length,
  const char *source_path,
  SourceRegistry *registry,
  char (*error)[ERR_MSG_SIZE]
) {
  return parse_source_with_includes_diagnostic(
    interpreter,
    source,
    length,
    source_path,
    registry,
    error,
    NULL // Diagnostic
  );
}

bool parse_source_with_metadata(
  Interpreter *interpreter,
  const char *source,
  size_t length,
  ProgramMetadata *metadata,
  char (*error)[ERR_MSG_SIZE]
) {
  return parse_source_impl(interpreter, source, length, NULL, NULL, metadata, NULL, error, NULL);
}

bool parse_source_with_includes_diagnostic_metadata(
  Interpreter *interpreter,
  const char *source,
  size_t length,
  const char *source_path,
  SourceRegistry *registry,
  ProgramMetadata *metadata,
  char (*error)[ERR_MSG_SIZE],
  ParseDiagnostic *diagnostic
) {
  return parse_source_with_includes_diagnostic_metadata_definitions(
    interpreter,
    source,
    length,
    source_path,
    registry,
    NULL, // Parse-time definitions
    metadata,
    error,
    diagnostic
  );
}

bool parse_source_with_definitions(
  Interpreter *interpreter,
  const char *source,
  size_t length,
  const ParseTimeDefinition *definitions,
  ProgramMetadata *metadata,
  char (*error)[ERR_MSG_SIZE]
) {
  return parse_source_impl(
    interpreter,
    source,
    length,
    NULL, // Source path
    NULL, // Include context
    metadata,
    definitions,
    error,
    NULL // Diagnostic
  );
}

bool parse_source_with_includes_diagnostic_metadata_definitions(
  Interpreter *interpreter,
  const char *source,
  size_t length,
  const char *source_path,
  SourceRegistry *registry,
  const ParseTimeDefinition *definitions,
  ProgramMetadata *metadata,
  char (*error)[ERR_MSG_SIZE],
  ParseDiagnostic *diagnostic
) {
  const char *path = source_path;
  if (path != NULL && strcmp(path, "/dev/stdin") == 0) path = NULL;

  IncludeFrame root = {0};
  IncludeContext context = { .registry = registry };
  struct stat info = {0};
  if (source_path != NULL && stat(source_path, &info) == 0) {
    root = (IncludeFrame) { .device = info.st_dev, .inode = info.st_ino };
    context.active = &root;
  }

  return parse_source_impl(
    interpreter,
    source,
    length,
    path,
    &context,
    metadata,
    definitions,
    error,
    diagnostic
  );
}
