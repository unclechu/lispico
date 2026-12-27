// Typed parse-time definitions shared by both parser frontends.
#pragma once

#include "parse-fragment-definitions.h"
#include "numeric-constants.h"
#include "numeric-operations.h"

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
#define PARSE_TIME_MACRO_KIND 200u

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
    NUMERIC_CONSTANT_ENTRY("empty-kind", TYPE_U32, u32, SYM_EMPTY)
    NUMERIC_CONSTANT_ENTRY("var-kind", TYPE_U32, u32, SYM_VARIABLE)
    NUMERIC_CONSTANT_ENTRY("native-fn-kind", TYPE_U32, u32, SYM_NATIVE_FUNCTION)
    NUMERIC_CONSTANT_ENTRY("macro-kind", TYPE_U32, u32, PARSE_TIME_MACRO_KIND)
    NUMERIC_CONSTANT_ENTRY("true", TYPE_U32, u32, 1u)
    NUMERIC_CONSTANT_ENTRY("false", TYPE_U32, u32, 0u)
    BYTE_ORDER_CONSTANTS(NUMERIC_CONSTANT_ENTRY)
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

// The same initial namespace is used for introspection and invocation. A
// structural function is recognized even where it cannot compute a value.
typedef enum {
  PARSE_NATIVE_NONE,
  PARSE_NATIVE_VALUE,
  PARSE_NATIVE_STRUCTURAL,
  PARSE_NATIVE_BOTH,
} ParseNativeCapability;

static ParseNativeCapability parse_native_capability(const char *name) {
  static const char *const structural[] = {
    "seq",
    "include",
    "instruction",
    "define",
    "local-define",
    "define-reduced",
    "local-define-reduced",
    "undefine",
    "macro",
    "macro-splice",
    "macro-if",
    "macro-repeat",
    "macro-while",
    "macro-emit",
    "macro-defer",
    "macro-assert",
    "error",
    "error-poly",
    "when-defined",
    "when-not-defined",
  };

  static const char *const values[] = {
    "str",
    "str-from-chars",
    "str-len",
    "str-size",
    "str-char",
    "str-slice",
    "str-take",
    "str-drop",
    "get",
    "define-ref",
    "has-env-var",
    "read-env-var",
    "type-of",
    "expr-size",
    "expr-is-seq",
    "kind-of",
    "type",
    "show",
    "stringify",
    "and",
    "or",
    "==",
    "!=",
    "<",
    "<=",
    ">",
    ">=",
  };

  if (
    strcmp(name, "descend") == 0 ||
    strcmp(name, "expand") == 0 ||
    strcmp(name, "expand-from") == 0 ||
    strcmp(name, "expand-macro") == 0 ||
    strcmp(name, "macro-get-arg") == 0 ||
    strcmp(name, "expr-get") == 0 ||
    strcmp(name, "expr-flatten-seq") == 0
  ) return PARSE_NATIVE_BOTH;

  for (
    size_t i = 0;
    i < (sizeof(structural) / sizeof(structural[0]));
    i++
  ) {
    if (strcmp(name, structural[i]) == 0) return PARSE_NATIVE_STRUCTURAL;
  }

  for (
    size_t i = 0;
    i < (sizeof(values) / sizeof(values[0]));
    i++
  ) {
    if (strcmp(name, values[i]) == 0) return PARSE_NATIVE_VALUE;
  }

  return find_numeric_function(name) != NULL ? PARSE_NATIVE_VALUE : PARSE_NATIVE_NONE;
}

static MacroDefinition* find_macro(const MacroContext *context, const char *name) {
  for (
    MacroDefinition *macro = context->first;
    macro != NULL;
    macro = macro->next
  ) {
    if (
      macro->generation != 0 &&
      !macro->retired &&
      strcmp(macro->name, name) == 0
    ) return macro;
  }
  return NULL;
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

// A generated include participates in its invocation’s local scope, but it
// does not implicitly inherit named arguments or substitute runtime names.
[[maybe_unused]]
static const MacroBinding* source_macro_bindings(const Parser *parser) {
  if (parser->active_macro == NULL || parser->active_macro->defer_scope == NULL)
    return NULL;
  return &parser->active_macro->defer_scope->include_bindings;
}

// Resolve the invocation’s mangled key without allocating temporary key text.
// A removed local does not mask an argument or global binding of the short name.
static const SourceDefinition* find_local_definition(
  const Parser *parser,
  const MacroBinding *bindings,
  const char *name
) {
  if (bindings == NULL || bindings->scope == NULL) return NULL;
  const char *prefix = bindings->scope->local_prefix;
  size_t length = strlen(prefix);
  for (
    const SourceDefinition *definition = parser->definitions->source;
    definition != NULL;
    definition = definition->next
  ) {
    if (
      definition->defined &&
      strncmp(definition->name, prefix, length) == 0 &&
      strcmp(definition->name + length, name) == 0
    ) return definition;
  }
  return NULL;
}

static const SourceDefinition* find_visible_source_definition(
  const Parser *parser,
  const MacroBinding *bindings,
  const char *name
) {
  const SourceDefinition *local = find_local_definition(parser, bindings, name);
  if (local != NULL) return local;
  return find_source_definition(parser, name);
}

// A source override may replace an initial value or explicitly mask its presence.
// A numeric zero or an empty string still constitutes a defined value.
[[maybe_unused]]
static const ParseTimeValue* find_unshadowed_initial_definition(
  const Parser *parser,
  const char *name,
  ParseTimeValue *numeric
) {
  const SourceDefinition *definition = find_source_definition(parser, name);
  if (definition != NULL) return NULL;
  return find_initial_definition(parser->definitions, name, numeric);
}

[[maybe_unused]]
static bool parse_time_variable_is_defined(
  const Parser *parser,
  const MacroBinding *bindings,
  const char *name
) {
  const SourceDefinition *definition = find_visible_source_definition(parser, bindings, name);
  if (definition != NULL) return definition->defined;
  ParseTimeValue numeric = {0};
  return find_initial_definition(parser->definitions, name, &numeric) != NULL;
}

// Compare global and invocation-local bindings using their encounter order.
// A tombstone masks initial entries but never masks an invocation’s argument.
[[maybe_unused]]
static uint32_t parse_time_kind(
  const Parser *parser,
  const MacroBinding *bindings,
  const char *name
) {
  if (find_local_definition(parser, bindings, name) != NULL) return SYM_VARIABLE;
  const SourceDefinition *definition = find_source_definition(parser, name);
  const MacroDefinition *macro = find_macro(parser->macros, name);
  for (
    const MacroBinding *binding = bindings;
    binding != NULL;
    binding = binding->next
  ) {
    if (binding->scope_only || strcmp(binding->name, name) != 0) continue;
    if (
      (
        definition == NULL ||
        !definition->defined ||
        definition->generation <= binding->generation
      ) &&
      (macro == NULL || macro->generation <= binding->generation)
    ) return SYM_VARIABLE;
    break;
  }
  if (macro != NULL) return PARSE_TIME_MACRO_KIND;
  if (definition != NULL) return definition->defined ? SYM_VARIABLE : SYM_EMPTY;
  ParseTimeValue numeric = {0};
  if (find_initial_definition(parser->definitions, name, &numeric) != NULL)
    return SYM_VARIABLE;
  if (parse_native_capability(name) != PARSE_NATIVE_NONE) return SYM_NATIVE_FUNCTION;
  return SYM_EMPTY;
}

static void free_macro_nodes(const MemoryState *memory, MacroNode *node) {
  while (node != NULL) {
    MacroNode *next = node->next;
    free_macro_nodes(memory, node->first_child);
    if (node->text != NULL) {
      memory_shred(memory, node->text, node->text_length + 1u); // +1 for `\0`
      memory_deallocate(memory, node->text);
    }
    memory_shred(memory, node, sizeof(*node));
    memory_deallocate(memory, node);
    node = next;
  }
}

// Free the formal names stored for a declaration such as `(args "a" "b")`.
static void free_macro_parameters(const MemoryState *memory, MacroParameter *parameter) {
  while (parameter != NULL) {
    MacroParameter *next = parameter->next;
    if (parameter->name != NULL) {
      memory_shred(memory, parameter->name, strlen(parameter->name) + 1u); // +1 for `\0`
      memory_deallocate(memory, parameter->name);
    }
    memory_shred(memory, parameter, sizeof(*parameter));
    memory_deallocate(memory, parameter);
    parameter = next;
  }
}

static void free_macro_definition(const MemoryState *memory, MacroDefinition *definition) {
  free_macro_nodes(memory, definition->body);
  free_macro_parameters(memory, definition->parameters);
  if (definition->name != NULL) {
    memory_shred(memory, definition->name, strlen(definition->name) + 1u); // +1 for `\0`.
    memory_deallocate(memory, definition->name);
  }
  memory_shred(memory, definition, sizeof(*definition));
  memory_deallocate(memory, definition);
}

[[maybe_unused]]
static void free_macro_context(const MemoryState *memory, MacroContext *context) {
  while (context->first != NULL) {
    MacroDefinition *definition = context->first;
    context->first = definition->next;
    free_macro_definition(memory, definition);
  }
  context->last = NULL;
  free_macro_nodes(memory, context->temporary_syntax);
  context->temporary_syntax = NULL;
}

// A replaced macro is invisible immediately, but its active invocations still
// borrow its template and formal names until deferred expansion has finished.
static void reclaim_retired_macros(const MemoryState *memory, MacroContext *context) {
  MacroDefinition **link = &context->first;
  context->last = NULL;
  while (*link != NULL) {
    MacroDefinition *definition = *link;
    if (definition->retired && definition->active_count == 0) {
      *link = definition->next;
      free_macro_definition(memory, definition);
    } else {
      context->last = definition;
      link = &definition->next;
    }
  }
}

static void retire_macro(Parser *parser, const char *name) {
  MacroDefinition *definition = find_macro(parser->macros, name);
  if (definition != NULL) {
    definition->retired = true;
    reclaim_retired_macros(&parser->interpreter->memory, parser->macros);
  }
}

static void free_source_definition(const MemoryState *memory, SourceDefinition *definition) {
  // Wipe the syntax tree and the inline name before releasing their storage.
  free_macro_nodes(memory, definition->syntax);
  memory_shred(memory, definition, definition->size);
  memory_deallocate(memory, definition);
}

// A captured expansion can redefine a value borrowed by its enclosing
// operation (for example the first operand of a comparison). Keep such
// entries alive until that operation finishes; they are no longer visible.
static bool source_definition_is_protected(
  const Parser *parser,
  const SourceDefinition *definition
) {
  return (
    parser->definitions->preserve_retired &&
    definition->generation <= parser->definitions->protected_generation
  );
}

static void release_source_definition(Parser *parser, SourceDefinition *definition) {
  if (source_definition_is_protected(parser, definition)) {
    definition->next = parser->definitions->retired;
    parser->definitions->retired = definition;
  } else {
    free_source_definition(&parser->interpreter->memory, definition);
  }
}

static void free_retired_source_definitions(
  const MemoryState *memory,
  ParseTimeDefinitionContext *context
) {
  while (context->retired != NULL) {
    SourceDefinition *definition = context->retired;
    context->retired = definition->next;
    free_source_definition(memory, definition);
  }
}

// A NULL AST means `undefine`. A successful call takes ownership of syntax.
// Prepare the replacement before releasing the previous definition, since the
// key may borrow its text and the initializer may reference its AST.
[[maybe_unused]]
static bool set_parse_time_definition(
  Parser *parser,
  const char *name,
  size_t length,
  MacroNode *syntax,
  bool allow_unrestricted_key
) {
  if (length == 0 || strlen(name) != length)
    return parser_fail(parser, "Parse-time flag name must be nonempty and contain no null bytes");
  ParseTimeValue numeric = {0};
  const ParseTimeValue *initial = find_initial_definition(parser->definitions, name, &numeric);
  bool existing_key = (
    initial != NULL ||
    find_source_definition(parser, name) != NULL ||
    find_macro(parser->macros, name) != NULL ||
    parse_native_capability(name) != PARSE_NATIVE_NONE
  );
  // Retain the source flag-key restrictions for new variables. A macro can
  // use any nonempty NUL-free key. Mangled local keys have already been
  // validated in their short form. Existing keys can always be replaced.
  if (!allow_unrestricted_key && !existing_key) {
    if (name[0] == '-')
      return parser_fail(parser, "Parse-time flag name cannot start with a dash");
    if (strchr(name, '=') != NULL)
      return parser_fail(parser, "Parse-time definition name cannot contain “=”");
  }

  // Find the link to the current override so replacing or unlinking it needs
  // no second traversal.
  ParseTimeDefinitionContext *context = parser->definitions;
  SourceDefinition **link = &context->source;
  while (*link != NULL && strcmp((*link)->name, name) != 0)
    link = &(*link)->next;
  SourceDefinition *previous = *link;

  // Every successful `define` establishes a new binding order, even when
  // the AST is identical to the previous or initial definition.
  if (syntax != NULL && context->generation >= UINT64_MAX)
    return parser_fail(parser, "Parse-time definition order exhausted");

  // An absent initial name needs no tombstone. Removing a source definition
  // also reveals any macro parameter it previously shadowed.
  if (syntax == NULL && initial == NULL && parse_native_capability(name) == PARSE_NATIVE_NONE) {
    retire_macro(parser, name);
    if (previous != NULL) {
      *link = previous->next;
      release_source_definition(parser, previous);
    }
    return true;
  }

  // +1 reserves the terminating NUL of the inline name.
  if (length > (SIZE_MAX - sizeof(SourceDefinition) - 1u))
    return parser_fail(parser, "Parse-time definition name exceeds allocation limit");
  size_t size = sizeof(SourceDefinition) + length + 1u;
  SourceDefinition *definition = memory_allocate(&parser->interpreter->memory, size);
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
  retire_macro(parser, name);
  *link = definition;
  if (previous != NULL) release_source_definition(parser, previous);
  return true;
}

// Publish only a complete template. Removing the previous global binding
// also installs a tombstone if the name originally belonged to the host or
// a native function, so undefining the replacement never resurrects it.
[[maybe_unused]]
static bool publish_macro(Parser *parser, MacroDefinition *definition) {
  if (parser->definitions->generation >= UINT64_MAX)
    return parser_fail(parser, "Parse-time definition order exhausted");
  if (!set_parse_time_definition(
    parser,
    definition->name,
    strlen(definition->name),
    NULL,
    true
  )) return false;
  parser->definitions->generation++;
  definition->generation = parser->definitions->generation;
  return true;
}

// Release parser-owned overrides on either success or failure. A second parse
// starts with the initial and host definitions and no source overrides.
[[maybe_unused]]
static void free_source_definitions(
  const MemoryState *memory,
  ParseTimeDefinitionContext *context
) {
  free_retired_source_definitions(memory, context);
  while (context->source != NULL) {
    SourceDefinition *definition = context->source;
    context->source = definition->next;
    free_source_definition(memory, definition);
  }
}
