// Typed parse-time definitions shared by both parser frontends.
#pragma once

#include "parse-fragment-definitions.h"
#include "numeric-constants.h"

#include <stdlib.h>
#include <string.h>

#ifdef PARSE_IMPLEMENTATION
#  define PARSE_PRIVATE static
#else
#  define PARSE_PRIVATE extern
#endif

PARSE_PRIVATE bool parser_fail(Parser *parser, const char *message);

#undef PARSE_PRIVATE

// Host definitions are borrowed. A zero-initialized value in a host node
// retains the original meaning of a presence-only flag, namely `u32:1`.
static const ParseTimeValue default_parse_time_value = {
  .kind = EXPR_U32,
  .data = 1u,
  .text = "1",
  .text_length = 1u,
};

// Names and expression lists are parse-time syntax kinds, not runtime
// `ValueType` entries. Reserve identifiers outside the runtime enumeration.
#define PARSE_TIME_TYPE_NAME 100u
#define PARSE_TIME_TYPE_EXPR 101u

// Keep the binary value, not a decimal spelling. In particular, subnormal
// constants and non-finite arithmetic results need not pass the source lexer.
static ParseTimeValue parse_time_numeric_value(Value value) {
  ParseTimeValue result = {0};
  switch (value.type) {
    case TYPE_U32:
      result.kind = EXPR_U32;
      result.data = value.as.u32;
      break;
    case TYPE_I32:
      result.kind = EXPR_I32;
      memcpy(&result.data, &value.as.i32, sizeof(result.data));
      break;
    case TYPE_F32:
      result.kind = EXPR_F32;
      memcpy(&result.data, &value.as.f32, sizeof(result.data));
      break;
    default: break;
  }
  return result;
}

// These initial definitions precede every explicit host or source definition.
// They have generation zero, like host entries, but explicit host entries
// win when both supply the same name. Immutable storage avoids modifying or
// allocating a caller’s definition list.
static const ParseTimeValue* find_builtin_parse_time_definition(
  const char *name,
  ParseTimeValue *numeric
) {
  #define NUMERIC_CONSTANT_ENTRY(key, type_id, member, val) \
    { .name = key, .value = { .type = type_id, .as.member = val } },
  static const struct {
    const char *name;
    Value value;
  } definitions[] = {
    NUMERIC_CONSTANT_ENTRY("u32", TYPE_U32, u32, TYPE_U32)
    NUMERIC_CONSTANT_ENTRY("i32", TYPE_U32, u32, TYPE_I32)
    NUMERIC_CONSTANT_ENTRY("f32", TYPE_U32, u32, TYPE_F32)
    NUMERIC_CONSTANT_ENTRY("s", TYPE_U32, u32, TYPE_STRING)
    NUMERIC_CONSTANT_ENTRY("name", TYPE_U32, u32, PARSE_TIME_TYPE_NAME)
    NUMERIC_CONSTANT_ENTRY("expr", TYPE_U32, u32, PARSE_TIME_TYPE_EXPR)
    NUMERIC_CONSTANT_ENTRY("true", TYPE_U32, u32, 1u)
    NUMERIC_CONSTANT_ENTRY("false", TYPE_U32, u32, 0u)
    NUMERIC_BOUNDARY_CONSTANTS(NUMERIC_CONSTANT_ENTRY)
    MATHEMATICAL_CONSTANTS(NUMERIC_CONSTANT_ENTRY)
  };
  #undef NUMERIC_CONSTANT_ENTRY

  // The caller supplies scratch storage for the bit representation of a
  // typed C constant. No shared mutable state or allocation is necessary.
  for (size_t i = 0; i < (sizeof(definitions) / sizeof(definitions[0])); i++) {
    if (strcmp(definitions[i].name, name) == 0) {
      *numeric = parse_time_numeric_value(definitions[i].value);
      return numeric;
    }
  }
  return NULL;
}

static const ParseTimeValue* find_initial_definition(
  const ParseTimeDefinitionContext *context,
  const char *name,
  ParseTimeValue *numeric
) {
  // Like repeated `-D` options, later host entries override earlier ones.
  const ParseTimeValue *value = find_builtin_parse_time_definition(name, numeric);
  for (
    const ParseTimeDefinition *definition = context->host;
    definition != NULL;
    definition = definition->next
  ) {
    if (definition->name != NULL && strcmp(definition->name, name) == 0)
      value = definition->value.kind == 0 ? &default_parse_time_value : &definition->value;
  }
  return value;
}

// Find the source entry, including an explicit mask of an initial definition.
static const SourceDefinition* find_source_definition(const Parser *parser, const char *name) {
  for (
    const SourceDefinition *definition = parser->definitions->source;
    definition != NULL;
    definition = definition->next
  ) {
    if (strcmp(definition->name, name) == 0) return definition;
  }
  return NULL;
}

// A source override may replace an initial value or explicitly mask its presence.
// A numeric zero or an empty string still constitutes a defined value.
static const ParseTimeValue* find_unshadowed_initial_definition(
  const Parser *parser,
  const char *name,
  ParseTimeValue *numeric
) {
  const SourceDefinition *definition = find_source_definition(parser, name);
  if (definition != NULL) return NULL;
  return find_initial_definition(parser->definitions, name, numeric);
}

static bool flag_is_defined(const Parser *parser, const char *name) {
  const SourceDefinition *definition = find_source_definition(parser, name);
  if (definition != NULL) return definition->defined;
  ParseTimeValue numeric = {0};
  return find_initial_definition(parser->definitions, name, &numeric) != NULL;
}

static void free_macro_nodes(MacroNode *node) {
  while (node != NULL) {
    MacroNode *next = node->next;
    free_macro_nodes(node->first_child);
    if (node->text != NULL) {
      wipe_memory(node->text, node->text_length + 1u); // +1 for `\0`
      free(node->text);
    }
    wipe_memory(node, sizeof(*node));
    free(node);
    node = next;
  }
}

static void free_source_definition(SourceDefinition *definition) {
  // Wipe the syntax tree and the inline name before releasing their storage.
  free_macro_nodes(definition->syntax);
  wipe_memory(definition, definition->size);
  free(definition);
}

// A NULL AST means `undefine`. A successful call takes ownership of syntax.
// Prepare the replacement before releasing the previous definition, since the
// key may borrow its text and the initializer may reference its AST.
static bool set_parse_time_definition(
  Parser *parser,
  const char *name,
  size_t length,
  MacroNode *syntax
) {
  if (length == 0 || strlen(name) != length)
    return parser_fail(parser, "Parse-time flag name must be nonempty and contain no null bytes");
  if (name[0] == '-')
    return parser_fail(parser, "Parse-time flag name cannot start with a dash");
  if (strchr(name, '=') != NULL)
    return parser_fail(parser, "Parse-time definition name cannot contain '='");

  // Find the link to the current override so replacing or unlinking it needs
  // no second traversal.
  ParseTimeDefinitionContext *context = parser->definitions;
  SourceDefinition **link = &context->source;
  while (*link != NULL && strcmp((*link)->name, name) != 0)
    link = &(*link)->next;
  SourceDefinition *previous = *link;
  ParseTimeValue numeric = {0};
  const ParseTimeValue *initial = find_initial_definition(context, name, &numeric);

  // Every successful `define` establishes a new binding order, even when
  // the AST is identical to the previous or initial definition.
  if (syntax != NULL && context->generation >= UINT64_MAX)
    return parser_fail(parser, "Parse-time definition order exhausted");

  // An absent initial name needs no tombstone. Removing a source definition
  // also reveals any macro parameter it previously shadowed.
  if (syntax == NULL && initial == NULL) {
    if (previous != NULL) {
      *link = previous->next;
      free_source_definition(previous);
    }
    return true;
  }

  // +1 reserves the terminating NUL of the inline name.
  if (length > (SIZE_MAX - sizeof(SourceDefinition) - 1u))
    return parser_fail(parser, "Parse-time definition name exceeds allocation limit");
  size_t size = sizeof(SourceDefinition) + length + 1u;
  SourceDefinition *definition = malloc(size);
  if (definition == NULL) return parser_fail(parser, "Unable to allocate parse-time definition");
  *definition = (SourceDefinition) {
    .next = previous != NULL ? previous->next : NULL,
    .defined = syntax != NULL,
    .syntax = syntax,
    .size = size,
  };
  memcpy(definition->name, name, length + 1u); // +1 includes the terminating NUL.
  if (syntax != NULL) {
    context->generation++;
    definition->generation = context->generation;
  }
  *link = definition;
  if (previous != NULL) free_source_definition(previous);
  return true;
}

// Release parser-owned overrides on either success or failure. A second parse
// starts with the initial and host definitions and no source overrides.
static void free_source_definitions(ParseTimeDefinitionContext *context) {
  while (context->source != NULL) {
    SourceDefinition *definition = context->source;
    context->source = definition->next;
    free_source_definition(definition);
  }
}

// A hack to suppress warnings about unused `static`s.
#ifndef PARSE_IMPLEMENTATION
typeof(&set_parse_time_definition) set_parse_time_definition_ref = &set_parse_time_definition;
typeof(&free_source_definitions) free_source_definitions_ref = &free_source_definitions;
typeof(&flag_is_defined) flag_is_defined_ref = &flag_is_defined;
typeof(&find_unshadowed_initial_definition) find_unshadowed_initial_definition_ref = &find_unshadowed_initial_definition;
#endif
