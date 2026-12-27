// Shared AST expansion machinery for the Lispico and Confetti parsers.
// Each frontend produces `MacroNode` trees and supplies the parser primitives
// below, including its own syntax-specific include parser. No lexing or source
// syntax lowering takes place here.

#pragma once

#include "parse-fragment-definitions.h"
#include "parse-fragment-compile-time.h"

#include <inttypes.h>
#include <stdlib.h>
#include <string.h>

#include "symbol-print.h"
#include "value-conversion.h"
#include "stdlib-comparisons.h"
#include "stdlib-strings.h"
#include "numeric-operations.h"

// A hack to deal with the warnings for `static` signatures without definition.
#ifdef PARSE_IMPLEMENTATION
#  define PARSE_PRIVATE static
#else
#  define PARSE_PRIVATE extern
#endif

PARSE_PRIVATE bool parser_fail(Parser *parser, const char *message);
PARSE_PRIVATE bool register_include_once(Parser *parser);

PARSE_PRIVATE void append_expressions(
  Interpreter *interpreter,
  ParsedExpressions *sequence,
  ParsedExpressions added
);

PARSE_PRIVATE bool parse_include_file(
  Parser *parser,
  const char *name,
  size_t include_position,
  size_t include_line,
  size_t include_column,
  ParsedExpressions *result
);

PARSE_PRIVATE bool new_expression(Parser *parser, uint32_t kind, uint32_t *index);
PARSE_PRIVATE bool allocate_text(Parser *parser, const char *text, size_t length, uint32_t *index);

#undef PARSE_PRIVATE

// Copy a macro name, parameter name or node text into independent owned storage.
// For a literal `"hello"`, the five decoded bytes are copied, followed by `\0`.
// This also allows templates to outlive the source buffers of included files.
static bool copy_macro_text(
  Parser *parser,
  const char *text,
  size_t length,
  char **output
) {
  if (length >= SIZE_MAX) return parser_fail(parser, "Macro text exceeds allocation limit");
  char *copy = memory_allocate(&parser->interpreter->memory, length + 1u); // +1 for `\0`
  if (copy == NULL) return parser_fail(parser, "Unable to allocate macro text");
  memcpy(copy, text, length);
  copy[length] = '\0';
  *output = copy;
  return true;
}

// Capture the position before consuming a syntax node or a macro form.
// A template `(+ x 1)` and its substituted argument retain distinct locations.
static ExpressionSourceLocation macro_source_location(const Parser *parser) {
  return (ExpressionSourceLocation) {
    .source_id = parser->source_id,
    .byte_offset = (uint32_t)parser->position,
    .line = (uint32_t)parser->line,
    .column = (uint32_t)parser->column,
  };
}

// Find the actual argument for an unquoted formal name. For bindings
// `a` -> `20` and `b` -> `(+ 1 2)`, looking up `b` returns the list AST.
static const MacroBinding* find_macro_binding(
  const MacroBinding *bindings,
  const char *name
) {
  const MacroBinding *binding = bindings;
  while (binding != NULL) {
    if (!binding->scope_only && strcmp(binding->name, name) == 0) return binding;
    binding = binding->next;
  }
  return NULL;
}

// A later source definition shadows an earlier argument binding.
static const MacroBinding* find_visible_macro_binding(
  const Parser *parser,
  const MacroBinding *bindings,
  const char *name
) {
  if (find_local_definition(parser, bindings, name) != NULL) return NULL;
  const MacroBinding *binding = find_macro_binding(bindings, name);
  const SourceDefinition *definition = find_source_definition(parser, name);
  const MacroDefinition *macro = find_macro(parser->macros, name);
  if (binding != NULL && macro != NULL && macro->generation > binding->generation)
    return NULL;
  if (
    binding != NULL &&
    definition != NULL &&
    definition->defined &&
    definition->generation > binding->generation
  ) return NULL;
  return binding;
}

// A borrowed syntax node or a generated literal with independently owned text.
typedef struct {
  MacroNode node;
  char *owned_text;
  bool detached_syntax; // A captured or selected AST already resolved in its original scope.
} MacroLiteral;

static void clean_macro_literal(const MemoryState *memory, MacroLiteral *literal) {
  if (literal->owned_text != NULL) {
    memory_shred(memory, literal->owned_text, literal->node.text_length + 1u); // +1 for `\0`
    memory_deallocate(memory, literal->owned_text);
  }
  memory_reset(memory, literal, sizeof(*literal));
}

static bool set_macro_literal_text(
  Parser *parser,
  MacroLiteral *literal,
  const char *text,
  size_t length
) {
  if (length > UINT32_MAX || length == SIZE_MAX)
    return parser_fail(parser, "Generated literal text is too long");
  if (!copy_macro_text(parser, text, length, &literal->owned_text)) return false;
  literal->node.text = literal->owned_text;
  literal->node.text_length = length;
  return true;
}

static Value macro_scalar_value(const MacroNode *node) {
  Value value = {0};
  switch (node->kind) {
    case EXPR_U32:
      value.type = TYPE_U32;
      value.as.u32 = node->data;
      break;
    case EXPR_I32:
      value.type = TYPE_I32;
      memcpy(&value.as.i32, &node->data, sizeof(node->data));
      break;
    case EXPR_F32:
      value.type = TYPE_F32;
      memcpy(&value.as.f32, &node->data, sizeof(node->data));
      break;
    case EXPR_STRING:
      value.type = TYPE_STRING;
      value.as.string = (String) {
        .data = node->text,
        .base = node->text,
        .length = node->text_length,
        .nul_terminated = true,
        .immutable_ref = true,
      };
      break;
    default: break;
  }
  return value;
}

static bool resolve_macro_literal(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  uint32_t depth,
  const char *invalid_message,
  MacroLiteral *result
);

// Value consumers reduce expressions; syntax inspection retrieves a binding’s
// AST without reduction. Argument classification preserves supplied syntax.
typedef enum {
  MACRO_LITERAL_VALUE,
  MACRO_LITERAL_CLASSIFY_SYNTAX,
  MACRO_LITERAL_CLASSIFY_ARGUMENT,
} MacroLiteralMode;

static bool resolve_macro_literal_impl(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  uint32_t depth,
  const char *invalid_message,
  MacroLiteralMode mode,
  MacroLiteral *result
);

// Capture an authored macro invocation without reserving runtime storage.
static bool capture_macro_expansion(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  MacroNode **result
);

// Inspectors borrow selected nodes, including children of captured expansions.
// Keep the root alive for the duration of the enclosing syntax operation.
static bool borrow_macro_expansion(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  const MacroNode **result
) {
  MacroNode *syntax = NULL;
  if (!capture_macro_expansion(parser, node, bindings, &syntax)) return false;
  syntax->next = parser->macros->temporary_syntax;
  parser->macros->temporary_syntax = syntax;
  *result = syntax;
  return true;
}

static void release_macro_temporaries(
  Parser *parser,
  MacroNode *checkpoint,
  bool preserve
) {
  // Only the outer operation may release earlier ASTs borrowed by its
  // operands. Emission and directive strings own their final results.
  if (!preserve) {
    while (parser->macros->temporary_syntax != checkpoint) {
      MacroNode *temporary = parser->macros->temporary_syntax;
      parser->macros->temporary_syntax = temporary->next;
      temporary->next = NULL;
      free_macro_nodes(&parser->interpreter->memory, temporary);
    }
    free_retired_source_definitions(&parser->interpreter->memory, parser->definitions);
    parser->definitions->preserve_retired = false;
    parser->definitions->protected_generation = 0;
  }
}

// Select raw actual syntax, rather than evaluating it. The index is a
// parse-time expression in this invocation; the selected argument retains
// the caller’s environment, just like a named parameter.
static bool select_macro_argument(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  uint32_t depth,
  const MacroNode **argument,
  const MacroBinding **argument_bindings
) {
  const MacroNode *index_node = node->first_child->next;
  if (index_node == NULL || index_node->next != NULL)
    return parser_fail(parser, "(macro-get-arg) expects exactly one argument");

  // Even an invocation with no named parameters has an implicit argc binding.
  // An explicitly named `argc` parameter may shadow the name, but cannot
  // change which invocation owns the actual argument sequence.
  const MacroBinding *invocation = bindings;
  while (invocation != NULL && !invocation->implicit_argc)
    invocation = invocation->next;
  if (invocation == NULL)
    return parser_fail(parser, "(macro-get-arg) requires an active macro expansion");

  MacroLiteral index = {0};
  bool success = false;
  // The index is one level below the argument selection expression.
  if (!resolve_macro_literal(
    parser,
    index_node,
    bindings,
    depth + 1u,
    "(macro-get-arg) index must be a parse-time u32 value",
    &index
  )) goto cleanup;
  if (index.node.kind != EXPR_U32) {
    parser_fail(parser, "(macro-get-arg) index must be u32");
    goto cleanup;
  }
  if (index.node.data >= invocation->argument_count) {
    char message[ERR_MSG_SIZE] = {0};
    snprintf(
      message,
      sizeof(message),
      "(macro-get-arg) argument index %" PRIu32 " is out of bounds (argument count is %zu)",
      index.node.data,
      invocation->argument_count
    );
    parser_fail(parser, message);
    memory_shred(&parser->interpreter->memory, message, sizeof(message));
    goto cleanup;
  }

  // Index zero refers to the first actual argument, including named ones.
  *argument = invocation->arguments;
  const MacroArgumentScope *scope = invocation->argument_scopes;
  for (uint32_t i = 0; i < index.node.data; ++i) {
    *argument = (*argument)->next;
    if (scope != NULL) scope = scope->next;
  }
  *argument_bindings = scope != NULL ? scope->bindings : invocation->value_bindings;
  success = true;
  goto cleanup;

  cleanup:
    clean_macro_literal(&parser->interpreter->memory, &index);
    return success;
}

// Select a child from an inspected list. The returned node borrows its
// storage from the original syntax, never from a generated scalar literal.
static bool select_expression_child(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  uint32_t depth,
  const MacroNode **result
);

// Flatten an inspected expression into independent owned syntax.
static bool flatten_expression_sequences(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  uint32_t depth,
  MacroNode **result
);

// Keep a transformed tree alive while an enclosing inspection borrows it.
static bool borrow_flattened_expression(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  uint32_t depth,
  const MacroNode **result
) {
  MacroNode *syntax = NULL;
  if (!flatten_expression_sequences(parser, node, bindings, depth, &syntax)) return false;
  syntax->next = parser->macros->temporary_syntax;
  parser->macros->temporary_syntax = syntax;
  *result = syntax;
  return true;
}

// Follow raw named or indexed argument references for syntax-sensitive uses,
// such as a function-name position. Only the index is evaluated. In ordinary
// syntax, implicit `argc` is not a formal parameter; a runtime name with that
// spelling remains a runtime name unless explicitly descended. Only explicit
// value evaluation may resolve a global definition as a computed head.
static bool resolve_macro_argument_syntax(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  uint32_t depth,
  bool allow_global,
  const MacroNode **result
) {
  *result = node;
  if (
    node == NULL ||
    bindings == NULL ||
    bindings->scope_only ||
    node->captured_argument ||
    node->literal_name
  ) return true;
  if (depth >= PARSER_MAX_DEPTH)
    return parser_fail(parser, "Maximum argument substitution depth exceeded");

  if (node->kind == EXPR_NAME) {
    const MacroBinding *binding = find_visible_macro_binding(parser, bindings, node->text);
    if (binding != NULL && !binding->implicit_argc) {
      return resolve_macro_argument_syntax(
        parser,
        binding->value,
        binding->value_bindings,
        depth + 1u, // Follow one caller binding.
        allow_global,
        result
      );
    }
    if (binding == NULL) {
      const SourceDefinition *definition =
        allow_global
          ? find_visible_source_definition(parser, bindings, node->text)
          : find_local_definition(parser, bindings, node->text);
      if (definition != NULL && definition->defined && definition->syntax != NULL)
        *result = definition->syntax;
    }
  } else if (node->kind == EXPR_LIST) {
    const MacroNode *head = NULL;
    if (!resolve_macro_argument_syntax(
      parser,
      node->first_child,
      bindings,
      depth + 1u, // Inspect the list’s head at the next level.
      allow_global,
      &head
    )) return false;
    if (head != NULL && head->kind == EXPR_NAME && strcmp(head->text, "expr-get") == 0) {
      if (parse_time_kind(parser, bindings, "expr-get") != SYM_NATIVE_FUNCTION)
        return parser_fail(parser, "Attempt to call a non-function parse-time binding");
      // Do not follow a selected name through the receiving macro’s bindings.
      return select_expression_child(parser, node, bindings, depth, result);
    }
    if (head != NULL && head->kind == EXPR_NAME && strcmp(head->text, "macro-get-arg") == 0) {
      if (parse_time_kind(parser, bindings, "macro-get-arg") != SYM_NATIVE_FUNCTION)
        return parser_fail(parser, "Attempt to call a non-function parse-time binding");
      const MacroNode *argument = NULL;
      const MacroBinding *argument_bindings = NULL;
      if (!select_macro_argument(
        parser,
        node,
        bindings,
        depth,
        &argument,
        &argument_bindings
      )) return false;
      return resolve_macro_argument_syntax(
        parser,
        argument,
        argument_bindings,
        depth + 1u, // Follow the selected actual argument.
        allow_global,
        result
      );
    }
  }
  return true;
}

// All syntax inspectors resolve a directly authored name to its visible binding.
// A name supplied by substitution or constructed explicitly is already syntax,
// so it need not identify a visible binding.
static bool inspect_macro_operand(
  Parser *parser,
  const MacroNode *argument,
  const MacroBinding *bindings,
  uint32_t depth,
  const char *function,
  const char *invalid_message,
  MacroLiteral *result
) {
  if (
    argument->kind == EXPR_NAME &&
    !argument->literal_name &&
    !argument->captured_argument
  ) {
    uint32_t kind = parse_time_kind(parser, bindings, argument->text);
    const char *reason = NULL;
    switch (kind) {
      case SYM_EMPTY:
        reason = "name is not defined";
        break;
      case SYM_NATIVE_FUNCTION:
        reason = "can’t inspect parse-time function (use (kind-of))";
        break;
      case PARSE_TIME_MACRO_KIND:
        reason = "can’t inspect bound macro (use (kind-of))";
        break;
      default:
        break;
    }
    if (reason != NULL) {
      char message[ERR_MSG_SIZE] = {0};
      snprintf(message, sizeof(message), "(%s) %s", function, reason);
      bool failed = parser_fail(parser, message);
      memory_shred(&parser->interpreter->memory, message, sizeof(message));
      return failed;
    }
  }

  // Preserve ordinary lists, but process explicit substitution and reduction
  // wrappers. The resolver preserves the AST obtained from a visible binding.
  return resolve_macro_literal_impl(
    parser,
    argument,
    bindings,
    depth,
    invalid_message,
    argument->kind == EXPR_LIST
      ? MACRO_LITERAL_CLASSIFY_ARGUMENT
      : MACRO_LITERAL_CLASSIFY_SYNTAX,
    result
  );
}

static bool inspect_expression_list(
  Parser *parser,
  const MacroNode *argument,
  const MacroBinding *bindings,
  uint32_t depth,
  const char *function,
  MacroLiteral *result
) {
  if (!inspect_macro_operand(
    parser,
    argument,
    bindings,
    depth,
    function,
    "Expected an unreduced expression",
    result
  )) return false;
  if (result->node.kind == EXPR_LIST || result->node.kind == MACRO_NODE_RAW_LIST)
    return true;
  char message[ERR_MSG_SIZE] = {0};
  snprintf(message, sizeof(message), "(%s) expects an expr operand", function);
  bool failed = parser_fail(parser, message);
  memory_shred(&parser->interpreter->memory, message, sizeof(message));
  return failed;
}

// Index the immediate children only. For a sequence, skip its structural
// marker, but retain nested sequences as individual children.
static const MacroNode* macro_expression_children(const MacroNode *node) {
  if (macro_expression_is_sequence(node)) return node->first_child->next;
  return node->first_child;
}

static bool select_expression_child(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  uint32_t depth,
  const MacroNode **result
) {
  if (depth >= PARSER_MAX_DEPTH)
    return parser_fail(parser, "Maximum expression inspection depth exceeded");
  const MacroNode *argument = node->first_child->next;
  if (argument == NULL || argument->next == NULL || argument->next->next != NULL)
    return parser_fail(parser, "(expr-get) expects exactly two arguments");

  MacroLiteral expression = {0};
  MacroLiteral index = {0};
  bool success = false;
  if (!inspect_expression_list(
    parser,
    argument,
    bindings,
    depth + 1u, // Inspect the operand one level below the call.
    "expr-get",
    &expression
  )) goto cleanup;
  if (!resolve_macro_literal(
    parser,
    argument->next,
    bindings,
    depth + 1u, // Reduce only the index operand.
    "(expr-get) index must be a parse-time u32 value",
    &index
  )) goto cleanup;
  if (index.node.kind != EXPR_U32) {
    parser_fail(parser, "(expr-get) index must be u32");
    goto cleanup;
  }

  const MacroNode *child = macro_expression_children(&expression.node);
  for (
    uint32_t i = 0;
    child != NULL && i < index.node.data;
    i++
  ) child = child->next;
  if (child == NULL) {
    parser_fail(parser, "(expr-get) index is out of bounds");
    goto cleanup;
  }
  // Inspected lists borrow their children from existing syntax. Cleaning the
  // temporary root descriptor does not free the selected node or its text.
  *result = child;
  success = true;
  goto cleanup;

  cleanup:
    clean_macro_literal(&parser->interpreter->memory, &index);
    clean_macro_literal(&parser->interpreter->memory, &expression);
    return success;
}

// A selected child is a single AST fragment, not its following siblings.
// Confetti’s private target-quoting wrapper represents a string in the
// translated AST, just as it does when rendered or emitted opaquely.
static bool expression_child_syntax(
  Parser *parser,
  const MacroNode *child,
  MacroNode *result
) {
  if (child->kind == MACRO_NODE_QUOTED_NAME) {
    const MacroNode *name = child->first_child;
    if (name == NULL || name->kind != EXPR_NAME)
      return parser_fail(parser, "(expr-get) invalid quoted target name");
    *result = (MacroNode) {
      .kind = EXPR_STRING,
      .text = name->text,
      .text_length = name->text_length,
      .location = child->location,
    };
  } else {
    *result = *child;
    result->next = NULL;
  }
  return true;
}

// Stringify one syntax operand independently of the call’s argument list.
// Both `stringify` and `error-poly` use this path, without dispatching a
// potentially shadowed `stringify` binding or reducing ordinary lists.
static bool stringify_macro_operand(
  Parser *parser,
  const MacroNode *argument,
  const MacroBinding *bindings,
  uint32_t depth,
  const char *function,
  const char *invalid,
  MacroLiteral *result
) {
  MacroLiteral operand = {0};
  char message[ERR_MSG_SIZE] = {0};
  bool success = false;
  if (!inspect_macro_operand(
    parser,
    argument,
    bindings,
    depth,
    function,
    invalid,
    &operand
  )) goto cleanup;
  result->node = (MacroNode) { .kind = EXPR_STRING, .location = argument->location };

  // Render lists using the frontend’s source syntax. Scalar text retains
  // its original spelling and is copied before releasing the operand.
  if (operand.node.kind == EXPR_LIST || operand.node.kind == MACRO_NODE_RAW_LIST) {
    if (!render_macro_syntax_with_options(
      &parser->interpreter->memory,
      &operand.node,
      parser->syntax_renderer,
      false,
      &result->owned_text,
      &result->node.text_length,
      &message
    )) {
      parser_fail(parser, message);
      goto cleanup;
    }
    result->node.text = result->owned_text;
    success = true;
  } else if (operand.node.text != NULL) {
    success = set_macro_literal_text(parser, result, operand.node.text, operand.node.text_length);
  } else parser_fail(parser, invalid);
  goto cleanup;

  cleanup:
    clean_macro_literal(&parser->interpreter->memory, &operand);
    memory_shred(&parser->interpreter->memory, message, sizeof(message));
    return success;
}

static bool transform_macro_literal(
  Parser *parser,
  const MacroNode *node,
  const char *name,
  const MacroBinding *bindings,
  uint32_t depth,
  MacroLiteral *result
) {
  const MacroNode *argument = node->first_child->next;
  bool conversion = strcmp(name, "type") == 0;
  bool show = strcmp(name, "show") == 0;
  ValueType target = TYPE_VOID;
  bool target_name = false;
  if (conversion) {
    if (argument == NULL || argument->next == NULL || argument->next->next != NULL)
      return parser_fail(parser, "(type) expects exactly two arguments");
    MacroLiteral type = {0};
    const char *invalid_type = "(type) expects target type as a supported u32 identifier";

    // Resolve the target in the same environment as the value, one level
    // below the conversion. The initial type definitions are not reserved.
    if (!resolve_macro_literal(parser, argument, bindings, depth + 1u, invalid_type, &type)) {
      clean_macro_literal(&parser->interpreter->memory, &type);
      return false;
    }

    // `name` is an AST kind, not a runtime `ValueType`. Keep it separate
    // from the scalar conversions shared with runtime `type`.
    if (type.node.kind == EXPR_U32) {
      switch (type.node.data) {
        case TYPE_U32: target = TYPE_U32; break;
        case TYPE_I32: target = TYPE_I32; break;
        case TYPE_F32: target = TYPE_F32; break;
        case TYPE_STRING: target = TYPE_STRING; break;
        case PARSE_TIME_TYPE_NAME: target_name = true; break;
        default: break;
      }
    }
    clean_macro_literal(&parser->interpreter->memory, &type);
    if (!target_name && target == TYPE_VOID) return parser_fail(parser, invalid_type);
    argument = argument->next;
  } else if (argument == NULL || argument->next != NULL) {
    return parser_fail(
      parser,
      show
        ? "(show) expects exactly one argument"
        : "(stringify) expects exactly one argument"
    );
  }

  if (!conversion && !show) {
    bool success = stringify_macro_operand(
      parser,
      argument,
      bindings,
      depth + 1u, // Inspect the operand one level below the call.
      name,
      "(stringify) expects a literal or expression",
      result
    );
    result->node.location = node->location;
    return success;
  }

  MacroLiteral operand = {0};
  MacroLiteral rendered = {0};
  bool success = false;
  char text[NUMBER_TEXT_CAPACITY] = {'\0'};
  char message[ERR_MSG_SIZE] = {'\0'};

  const char *invalid =
    target_name
      ? "(type name) expects a string literal"
      : conversion
        ? "(type) expects a scalar literal"
        : "(show) expects a literal or expression";

  // Value conversion reduces its operand; text inspection uses the same
  // binding and syntax rules as `type-of`. Both introduce one recursion level.
  if (conversion) {
    if (!resolve_macro_literal(parser, argument, bindings, depth + 1u, invalid, &operand))
      goto cleanup;
  } else if (!inspect_macro_operand(
    parser,
    argument,
    bindings,
    depth + 1u,
    name,
    invalid,
    &operand
  )) goto cleanup;
  result->node = (MacroNode) { .kind = EXPR_STRING, .location = node->location };

  // Show retains the rendered tree temporarily for the same type wrapper
  // used for scalar text, without emitting or evaluating its children.
  bool expression = operand.node.kind == EXPR_LIST || operand.node.kind == MACRO_NODE_RAW_LIST;
  if (!conversion && expression) {
    if (!render_macro_syntax_with_options(
      &parser->interpreter->memory,
      &operand.node,
      parser->syntax_renderer,
      true,
      &rendered.owned_text,
      &rendered.node.text_length,
      &message
    )) {
      parser_fail(parser, message);
      goto cleanup;
    }
    rendered.node.text = rendered.owned_text;
  } else if (operand.node.text == NULL) {
    parser_fail(parser, invalid);
    goto cleanup;
  }

  if (target_name) {
    if (operand.node.kind != EXPR_STRING) {
      parser_fail(parser, invalid);
      goto cleanup;
    }

    // Names are stored as NUL-terminated symbol keys. Apply the same size
    // limit as ordinary names, reserving one byte for `\0`. An embedded NUL
    // would silently truncate the name during runtime symbol lookup.
    // Do not lex the string as source: even a name like “123” or “a b” can
    // identify a symbol defined through a string-based operation such as `var`.
    if (
      operand.node.text_length == 0 ||
      operand.node.text_length >= SYMBOL_NAME_SIZE ||
      memchr(operand.node.text, '\0', operand.node.text_length) != NULL
    ) {
      parser_fail(
        parser,
        "(type name) expects a nonempty name within SYMBOL_NAME_SIZE without null bytes"
      );
      goto cleanup;
    }

    // Copy the text before cleaning the operand. The generated name is
    // emitted as syntax, without looking up a runtime symbol during parsing.
    result->node.kind = EXPR_NAME;
    result->node.literal_name = true;
    success = set_macro_literal_text(
      parser,
      result,
      operand.node.text,
      operand.node.text_length
    );
    goto cleanup;
  }

  Value value = macro_scalar_value(&operand.node);
  if (conversion) {
    if (value.type == TYPE_VOID) {
      parser_fail(parser, invalid);
      goto cleanup;
    }
    Value converted = {0};
    if (!convert_scalar_value_with_memory(
      &parser->interpreter->memory,
      value,
      target,
      &text,
      &converted,
      name,
      &message
    )) {
      parser_fail(parser, message);
      goto cleanup;
    }
    if (target == TYPE_STRING) {
      success = set_macro_literal_text(
        parser,
        result,
        converted.as.string.data,
        converted.as.string.length
      );
      goto cleanup;
    }
    switch (target) {
      case TYPE_U32:
        result->node.kind = EXPR_U32;
        result->node.data = converted.as.u32;
        break;
      case TYPE_I32:
        result->node.kind = EXPR_I32;
        memcpy(&result->node.data, &converted.as.i32, sizeof(result->node.data));
        break;
      case TYPE_F32:
        result->node.kind = EXPR_F32;
        memcpy(&result->node.data, &converted.as.f32, sizeof(result->node.data));
        break;
      default: goto cleanup;
    }
    // Explicit conversion replaces the old lexeme with canonical numeric text.
    int length = format_scalar_number(text, sizeof(text), converted);
    if (length < 0 || (size_t)length >= sizeof(text)) {
      parser_fail(parser, "(type) unable to format number");
      goto cleanup;
    }
    success = set_macro_literal_text(parser, result, text, (size_t)length);
    goto cleanup;
  }

  if (value.type == TYPE_STRING) {
    // The runtime formatter uses the exact same quoted/escaped representation.
    char *shown = show_Value_with_memory(&parser->interpreter->memory, value);
    if (shown == NULL) {
      parser_fail(parser, "(show) unable to render string");
      goto cleanup;
    }
    result->owned_text = shown;
    result->node.text = shown;
    result->node.text_length = strlen(shown);
    if (result->node.text_length > UINT32_MAX) {
      parser_fail(parser, "Generated literal text is too long");
      goto cleanup;
    }
    success = true;
    goto cleanup;
  }

  const char *kind =
    expression
      ? "TYPE_EXPR"
      : value.type == TYPE_VOID
        ? "TYPE_NAME"
        : show_ValueType(value.type);
  const MacroNode *shown_operand = expression ? &rendered.node : &operand.node;
  size_t prefix = strlen(kind);
  size_t length = shown_operand->text_length;

  // Ensure that neither the allocation size nor the stored string
  // length overflows its respective integer type.
  //
  // The allocation size includes two parentheses and a terminating
  // NUL byte (−3), whereas the stored string length includes only
  // the two parentheses (−2).
  if (length > (SIZE_MAX - prefix - 3u) || length > (UINT32_MAX - prefix - 2u)) {
    parser_fail(parser, "Generated literal text is too long");
    goto cleanup;
  }

  // +2 is for the opening and closing parentheses.
  // The terminating NUL byte is not included in the string length.
  size_t total = prefix + length + 2u;

  char *shown = memory_allocate(&parser->interpreter->memory, total + 1u); // +1 for `\0`.
  if (shown == NULL) {
    parser_fail(parser, "(show) unable to allocate rendered literal");
    goto cleanup;
  }

  memcpy(shown, kind, prefix);
  shown[prefix] = '(';

  // Copy the operand text after the type name and the opening parenthesis (+1).
  // Example:
  //            ↓ Copy starts here
  //   TYPE_U32(1_000)
  //   ↳prefix↲     ↑ Copy ends here
  memcpy(shown + (prefix + 1u), shown_operand->text, length);

  shown[total - 1u] = ')';
  shown[total] = '\0';
  result->owned_text = shown;
  result->node.text = shown;
  result->node.text_length = total;
  success = true;
  goto cleanup;

  cleanup:
    clean_macro_literal(&parser->interpreter->memory, &rendered);
    clean_macro_literal(&parser->interpreter->memory, &operand);
    memory_shred(&parser->interpreter->memory, text, sizeof(text));
    memory_shred(&parser->interpreter->memory, message, sizeof(message));
    return success;
}

// Boolean results are ordinary u32 literals. Their canonical spelling also
// allows another parse-time function to stringify or convert the result.
// The two spellings are static strings, so the result does not own them.
static void set_macro_boolean(
  MacroLiteral *result,
  const MacroNode *source,
  bool truth
) {
  result->node = (MacroNode) {
    .kind = EXPR_U32,
    .data = truth ? 1u : 0u,
    .text = truth ? "1" : "0",
    .text_length = 1,
    .location = source->location,
  };
}

// A bare name in a condition must reference a macro parameter or a definition.
// Once resolved, its value may itself be a name (e.g. comparing `foo` with `foo`).
static bool resolve_condition_operand(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  uint32_t depth,
  MacroLiteral *result
) {
  if (
    node != NULL &&
    node->kind == EXPR_NAME &&
    find_macro_binding(bindings, node->text) == NULL &&
    !parse_time_variable_is_defined(parser, bindings, node->text)
  ) return parser_fail(parser, "Unbound macro parameter or undefined parse-time name");

  return resolve_macro_literal(
    parser,
    node,
    bindings,
    depth,
    "Unsupported parse-time expression",
    result
  );
}

// Resolve a condition once and apply the same numeric truth rules as runtime
// assertions and boolean operators. No runtime variable lookup is involved.
static bool resolve_macro_condition(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  uint32_t depth,
  const char *invalid_message,
  bool *truth
) {
  MacroLiteral operand = {0};
  bool success = false;
  if (!resolve_condition_operand(parser, node, bindings, depth, &operand))
    goto cleanup;

  Value value = macro_scalar_value(&operand.node);
  switch (value.type) {
    case TYPE_U32:
      *truth = value.as.u32 != 0;
      break;
    case TYPE_I32:
      *truth = value.as.i32 != 0;
      break;
    case TYPE_F32:
      *truth = value.as.f32 != 0.0f;
      break;
    default:
      parser_fail(parser, invalid_message);
      goto cleanup;
  }
  success = true;
  goto cleanup;

  cleanup:
    clean_macro_literal(&parser->interpreter->memory, &operand);
    return success;
}

// Each reached operand is resolved once. The empty forms use the same
// identities as the runtime forms: `(and)` is true and `(or)` is false.
static bool evaluate_macro_boolean_chain(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  uint32_t depth,
  bool conjunction,
  MacroLiteral *result
) {
  bool truth = conjunction;
  for (
    const MacroNode *argument = node->first_child->next;
    argument != NULL;
    argument = argument->next
  ) {
    // Enter the operand’s parse-time expression, counting the recursive step.
    if (!resolve_macro_condition(
      parser,
      argument,
      bindings,
      depth + 1u,
      "Parse-time condition must be a numeric value",
      &truth
    )) return false;

    // Do not resolve, validate semantically, or execute any later operand.
    if (conjunction ? !truth : truth) break;
  }
  set_macro_boolean(result, node, truth);
  return true;
}

// Only these six normalized list heads designate strict comparisons.
static ScalarComparison macro_comparison_operation(const char *name) {
  if (strcmp(name, "==") == 0) return SCALAR_COMPARISON_EQUAL;
  if (strcmp(name, "!=") == 0) return SCALAR_COMPARISON_NOT_EQUAL;
  if (strcmp(name, "<") == 0) return SCALAR_COMPARISON_LESS;
  if (strcmp(name, "<=") == 0) return SCALAR_COMPARISON_LESS_EQUAL;
  if (strcmp(name, ">") == 0) return SCALAR_COMPARISON_GREATER;
  if (strcmp(name, ">=") == 0) return SCALAR_COMPARISON_GREATER_EQUAL;
  return SCALAR_COMPARISON_NONE;
}

static bool evaluate_macro_comparison(
  Parser *parser,
  const MacroNode *node,
  ScalarComparison operation,
  const MacroBinding *bindings,
  uint32_t depth,
  MacroLiteral *result
) {
  const MacroNode *left = node->first_child->next;
  if (left == NULL || left->next == NULL || left->next->next != NULL)
    return parser_fail(parser, "Parse-time comparison expects exactly two arguments");

  MacroLiteral a = {0};
  MacroLiteral b = {0};
  bool success = false;
  bool truth = false;

  // Each operand is one level deeper in the parse-time expression tree.
  if (!resolve_condition_operand(parser, left, bindings, depth + 1u, &a)) goto cleanup;
  if (!resolve_condition_operand(parser, left->next, bindings, depth + 1u, &b)) goto cleanup;

  if (a.node.kind != b.node.kind) {
    parser_fail(parser, "Parse-time comparison requires operands of the same type");
    goto cleanup;
  }

  if (a.node.kind == EXPR_NAME) {
    // Names are syntax, not runtime symbols. Only exact equality is defined.
    if (operation != SCALAR_COMPARISON_EQUAL && operation != SCALAR_COMPARISON_NOT_EQUAL) {
      parser_fail(parser, "Cannot order names; use (stringify) to compare their text");
      goto cleanup;
    }
    bool equal = strcmp(a.node.text, b.node.text) == 0;
    truth = operation == SCALAR_COMPARISON_EQUAL ? equal : !equal;
  } else {
    Value av = macro_scalar_value(&a.node);
    Value bv = macro_scalar_value(&b.node);
    // The runtime and parser share the same strict scalar comparison logic,
    // including byte-aware string ordering and direct numeric operators.
    if (!compare_scalar_values(av, bv, operation, &truth)) {
      parser_fail(parser, "Unsupported parse-time comparison operand");
      goto cleanup;
    }
  }
  set_macro_boolean(result, node, truth);
  success = true;
  goto cleanup;

  cleanup:
    clean_macro_literal(&parser->interpreter->memory, &a);
    clean_macro_literal(&parser->interpreter->memory, &b);
    return success;
}

static bool resolve_definition_value(
  Parser *parser,
  const MacroNode *source,
  const ParseTimeValue *value,
  MacroLiteral *result
);

static bool evaluate_macro_kind_of(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  uint32_t depth,
  MacroLiteral *result
) {
  const MacroNode *argument = node->first_child->next;
  if (argument == NULL || argument->next != NULL)
    return parser_fail(parser, "(kind-of) expects exactly one string key");

  MacroLiteral key = {0};
  bool success = false;
  if (!resolve_macro_literal(
    parser,
    argument,
    bindings,
    depth + 1u,
    "(kind-of) expects a string key",
    &key
  )) goto cleanup;
  if (key.node.kind != EXPR_STRING) {
    parser_fail(parser, "(kind-of) expects a string key");
    goto cleanup;
  }
  if (key.node.text_length == 0 || memchr(key.node.text, '\0', key.node.text_length) != NULL) {
    parser_fail(parser, "(kind-of) key must be nonempty and contain no NUL bytes");
    goto cleanup;
  }
  ParseTimeValue value = {
    .kind = EXPR_U32,
    .data = parse_time_kind(parser, bindings, key.node.text),
  };
  success = resolve_definition_value(parser, node, &value, result);
  goto cleanup;

  cleanup:
    clean_macro_literal(&parser->interpreter->memory, &key);
    return success;
}

// Return an independently owned name, not a pointer into a replaceable entry.
static bool evaluate_macro_define_ref(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  uint32_t depth,
  MacroLiteral *result
) {
  const MacroNode *argument = node->first_child->next;
  if (argument == NULL || argument->next != NULL)
    return parser_fail(parser, "(define-ref) expects exactly one string key");
  MacroLiteral key = {0};
  bool success = false;
  if (!resolve_macro_literal(
    parser,
    argument,
    bindings,
    depth + 1u,
    "(define-ref) expects a string key",
    &key
  )) goto cleanup;
  if (key.node.kind != EXPR_STRING) {
    parser_fail(parser, "(define-ref) expects a string key");
    goto cleanup;
  }
  if (key.node.text_length == 0 || memchr(key.node.text, '\0', key.node.text_length) != NULL) {
    parser_fail(parser, "(define-ref) key must be nonempty and contain no NUL bytes");
    goto cleanup;
  }
  if (
    find_visible_macro_binding(parser, bindings, key.node.text) != NULL ||
    parse_time_kind(parser, bindings, key.node.text) != SYM_VARIABLE
  ) {
    parser_fail(parser, "(define-ref) requires a visible definition, not an argument or function");
    goto cleanup;
  }
  const SourceDefinition *local = find_local_definition(parser, bindings, key.node.text);
  const char *name = local != NULL ? local->name : key.node.text;
  result->node = (MacroNode) { .kind = EXPR_STRING, .location = node->location };
  success = set_macro_literal_text(parser, result, name, strlen(name));
  goto cleanup;

  cleanup:
    clean_macro_literal(&parser->interpreter->memory, &key);
    return success;
}

// Read the process environment during parsing, without invoking the runtime
// evaluator. Both forms share the runtime environment helpers’ string rules.
static bool evaluate_macro_environment_variable(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  uint32_t depth,
  bool read,
  MacroLiteral *result
) {
  const MacroNode *argument = node->first_child->next;
  if (argument == NULL || (argument->next != NULL && !read))
    return parser_fail(
      parser,
      read
        ? "(read-env-var) expects 1 or 2 arguments"
        : "(has-env-var) expects exactly one argument"
    );
  const MacroNode *fallback = argument->next;
  if (fallback != NULL && fallback->next != NULL)
    return parser_fail(parser, "(read-env-var) expects 1 or 2 arguments");

  MacroLiteral key = {0};
  MacroLiteral default_value = {0};
  bool success = false;

  // Resolve each supplied operand one recursive level below this form.
  // The key must be a string, just like the runtime environment variable name.
  if (!resolve_condition_operand(parser, argument, bindings, depth + 1u, &key))
    goto cleanup;
  if (key.node.kind != EXPR_STRING) {
    parser_fail(parser, "Environment variable name must be a parse-time string");
    goto cleanup;
  }
  if (
    key.node.text_length == 0 ||
    memchr(key.node.text, '\0', key.node.text_length) != NULL ||
    memchr(key.node.text, '=', key.node.text_length) != NULL
  ) {
    parser_fail(parser, "Invalid environment variable name");
    goto cleanup;
  }

  // Validate the default even when the variable has a nonempty value, matching
  // runtime `(read-env-var)`. No later lookup can invalidate these literals.
  if (fallback != NULL) {
    if (!resolve_condition_operand(parser, fallback, bindings, depth + 1u, &default_value))
      goto cleanup;
    if (default_value.node.kind != EXPR_STRING) {
      parser_fail(parser, "(read-env-var) default must be a parse-time string");
      goto cleanup;
    }
  }

  // Resolved literal text is NUL-terminated. `getenv()` returns NULL for an
  // absent variable, whereas an existing empty variable is still present.
  const char *environment_value = getenv(key.node.text);
  if (!read) {
    set_macro_boolean(result, node, environment_value != NULL);
    success = true;
    goto cleanup;
  }
  if (environment_value == NULL && fallback == NULL) {
    char message[ERR_MSG_SIZE] = {0};
    snprintf(
      message,
      sizeof(message),
      "(read-env-var) environment variable “%s” is not set",
      key.node.text
    );
    parser_fail(parser, message);
    memory_shred(&parser->interpreter->memory, message, sizeof(message));
    goto cleanup;
  }

  // Like Bash `${NAME:-default}`, use the fallback for both unset and empty
  // variables. Preserve its explicit byte length, including embedded NULs.
  const char *text = environment_value;
  size_t length = 0;
  if (fallback != NULL && (environment_value == NULL || environment_value[0] == '\0')) {
    text = default_value.node.text;
    length = default_value.node.text_length;
  } else {
    length = strlen(environment_value);
  }

  // Copy the chosen value before releasing operands. Process environment
  // storage is borrowed and must never be retained in the final AST or wiped.
  result->node = (MacroNode) {
    .kind = EXPR_STRING,
    .location = node->location,
  };
  success = set_macro_literal_text(parser, result, text, length);
  goto cleanup;

  cleanup:
    clean_macro_literal(&parser->interpreter->memory, &default_value);
    clean_macro_literal(&parser->interpreter->memory, &key);
    return success;
}

// Inspect one AST fragment. Only explicit reduction/substitution wrappers
// are executed here; even a directly authored arithmetic list is syntax.
static bool evaluate_macro_type_of(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  uint32_t depth,
  MacroLiteral *result
) {
  const MacroNode *argument = node->first_child->next;
  if (argument == NULL || argument->next != NULL)
    return parser_fail(parser, "(type-of) expects exactly one argument");

  MacroLiteral operand = {0};
  bool success = false;
  if (!inspect_macro_operand(
    parser,
    argument,
    bindings,
    depth + 1u,
    "type-of",
    "Unsupported (type-of) operand",
    &operand
  )) goto cleanup;

  ParseTimeValue value = { .kind = EXPR_U32 };
  switch (operand.node.kind) {
    case EXPR_U32: value.data = TYPE_U32; break;
    case EXPR_I32: value.data = TYPE_I32; break;
    case EXPR_F32: value.data = TYPE_F32; break;
    case EXPR_STRING: value.data = TYPE_STRING; break;
    case EXPR_NAME: value.data = PARSE_TIME_TYPE_NAME; break;
    case EXPR_LIST:
    case MACRO_NODE_RAW_LIST: value.data = PARSE_TIME_TYPE_EXPR; break;
    default:
      parser_fail(parser, "Unsupported (type-of) operand");
      goto cleanup;
  }
  success = resolve_definition_value(parser, node, &value, result);
  goto cleanup;

  cleanup:
    clean_macro_literal(&parser->interpreter->memory, &operand);
    return success;
}

// Both queries inspect the same list representation as `expr-get`.
static bool evaluate_macro_expression_query(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  uint32_t depth,
  bool sequence_query,
  MacroLiteral *result
) {
  const char *function = sequence_query ? "expr-is-seq" : "expr-size";
  const MacroNode *argument = node->first_child->next;
  if (argument == NULL || argument->next != NULL) {
    return parser_fail(
      parser,
      sequence_query
        ? "(expr-is-seq) expects exactly one argument"
        : "(expr-size) expects exactly one argument"
    );
  }
  MacroLiteral expression = {0};
  bool success = false;
  if (!inspect_expression_list(
    parser,
    argument,
    bindings,
    depth + 1u, // Inspect the operand one level below the call.
    function,
    &expression
  )) goto cleanup;

  if (sequence_query) {
    set_macro_boolean(result, node, macro_expression_is_sequence(&expression.node));
    success = true;
    goto cleanup;
  }

  ParseTimeValue value = { .kind = EXPR_U32 };
  for (
    const MacroNode *child = macro_expression_children(&expression.node);
    child != NULL;
    child = child->next
  ) {
    if (value.data == UINT32_MAX) {
      parser_fail(parser, "(expr-size) expression size exceeds u32");
      goto cleanup;
    }
    value.data++;
  }
  success = resolve_definition_value(parser, node, &value, result);
  goto cleanup;

  cleanup:
    clean_macro_literal(&parser->interpreter->memory, &expression);
    return success;
}

// Store resolved fragments until the exact output length is known. Resolving
// each fragment once avoids repeating transformations or quadratic copying.
typedef struct MacroStringFragment {
  MacroLiteral literal;
  struct MacroStringFragment *next;
} MacroStringFragment;

static bool concatenate_macro_strings(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  uint32_t depth,
  MacroLiteral *result
) {
  MacroStringFragment *first = NULL;
  MacroStringFragment **tail = &first;
  size_t total = 0;
  bool success = false;

  for (
    const MacroNode *argument = node->first_child->next;
    argument != NULL;
    argument = argument->next
  ) {
    MacroStringFragment *fragment = memory_allocate(
      &parser->interpreter->memory,
      sizeof(*fragment)
    );
    if (fragment == NULL) {
      parser_fail(parser, "(str) unable to allocate string fragment");
      goto cleanup;
    }
    *fragment = (MacroStringFragment) {0};
    *tail = fragment;
    tail = &fragment->next;

    // A fragment is one recursive expression below the concatenation.
    if (!resolve_macro_literal(
      parser,
      argument,
      bindings,
      depth + 1u,
      "(str) all arguments must be parse-time strings",
      &fragment->literal
    )) goto cleanup;
    if (fragment->literal.node.kind != EXPR_STRING) {
      parser_fail(parser, "(str) all arguments must be parse-time strings");
      goto cleanup;
    }

    size_t length = fragment->literal.node.text_length;
    // Reserve one byte for the terminating NUL, which is not part of the
    // stored string length. The final AST also requires a uint32_t length.
    if (length > (SIZE_MAX - total - 1u) || length > (UINT32_MAX - total)) {
      parser_fail(parser, "(str) resulting string is too long");
      goto cleanup;
    }
    total += length;
  }

  char *text = memory_allocate(&parser->interpreter->memory, total + 1u); // +1 for `\0`.
  if (text == NULL) {
    parser_fail(parser, "(str) unable to allocate resulting string");
    goto cleanup;
  }
  size_t offset = 0;
  for (
    const MacroStringFragment *fragment = first;
    fragment != NULL;
    fragment = fragment->next
  ) {
    size_t length = fragment->literal.node.text_length;
    memcpy(text + offset, fragment->literal.node.text, length);
    offset += length;
  }
  text[total] = '\0';
  result->node = (MacroNode) {
    .kind = EXPR_STRING,
    .text = text,
    .text_length = total,
    .location = node->location,
  };
  result->owned_text = text;
  success = true;
  goto cleanup;

  cleanup:
    // Fragments may borrow source syntax or own transformation results.
    // The literal cleanup handles both, and every fragment is then wiped.
    while (first != NULL) {
      MacroStringFragment *next = first->next;
      clean_macro_literal(&parser->interpreter->memory, &first->literal);
      memory_shred(&parser->interpreter->memory, first, sizeof(*first));
      memory_deallocate(&parser->interpreter->memory, first);
      first = next;
    }
    return success;
}

// Explicitly lower a parse-time expression to a runtime literal or name.
// A name result is emitted without consulting the definition context again.
static bool descend_macro_expression(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  uint32_t depth,
  MacroLiteral *result
) {
  const MacroNode *argument = node->first_child->next;
  if (argument == NULL || argument->next != NULL)
    return parser_fail(parser, "(descend) expects exactly one parse-time expression");

  // The descended expression is one recursive level below the wrapper.
  if (!resolve_condition_operand(parser, argument, bindings, depth + 1u, result))
    return false;
  // A resolved name becomes a runtime name expression, not its current value.
  // Bare operands without a parameter or definition are still rejected.
  result->node.location = node->location;
  return true;
}

// Materialize a host or initial definition as a literal. A constructed name
// value is distinct from an unreduced name reference.
// Host-provided numeric values may omit their original spelling; in that case
// use the same canonical representation as an explicit `type` conversion.
static bool resolve_definition_value(
  Parser *parser,
  const MacroNode *source,
  const ParseTimeValue *value,
  MacroLiteral *result
) {
  if (
    value->kind != EXPR_U32 &&
    value->kind != EXPR_I32 &&
    value->kind != EXPR_F32 &&
    value->kind != EXPR_STRING &&
    value->kind != EXPR_NAME
  ) return parser_fail(parser, "Unsupported parse-time definition type");

  result->node = (MacroNode) {
    .kind = value->kind,
    .literal_name = value->kind == EXPR_NAME,
    .data = value->data,
    // The MacroNode representation uses mutable pointers for owned syntax;
    // this resolved node only borrows its text and never modifies it.
    .text = (char *)value->text,
    .text_length = value->text_length,
    .location = source->location,
  };
  if (value->text != NULL) {
    // Host values need not originate in either source parser. Protect the
    // expression length field and the runtime’s NUL-terminated symbol keys.
    if (value->text_length > UINT32_MAX || value->text_length >= SIZE_MAX)
      return parser_fail(parser, "Parse-time definition text exceeds allocation limit");
    if (
      value->kind == EXPR_NAME &&
      (
        value->text_length <= 0 ||
        value->text_length >= SYMBOL_NAME_SIZE ||
        memchr(value->text, '\0', value->text_length) != NULL
      )
    ) return parser_fail(parser, "Invalid parse-time definition name value");
    return true;
  }
  if (value->kind == EXPR_NAME || value->kind == EXPR_STRING)
    return parser_fail(parser, "Missing parse-time definition text");

  char text[NUMBER_TEXT_CAPACITY] = {0};
  int length;
  if (
    value->kind == EXPR_F32 &&
    (value->data & UINT32_C(0x7F800000)) == UINT32_C(0x7F800000)
  ) {
    // Canonical spelling is diagnostic text, not the value’s representation.
    // Do not promote a signaling NaN to double merely to format that text.
    length = snprintf(
      text,
      sizeof(text),
      "%s%s",
      (value->data & UINT32_C(0x80000000)) != 0 ? "-" : "",
      (value->data & UINT32_C(0x007FFFFF)) != 0 ? "nan" : "inf"
    );
  } else {
    length = format_scalar_number(text, sizeof(text), macro_scalar_value(&result->node));
  }
  bool success = false;
  if (length < 0 || (size_t)length >= sizeof(text))
    parser_fail(parser, "Unable to format parse-time definition value");
  else
    success = set_macro_literal_text(parser, result, text, (size_t)length);
  memory_shred(&parser->interpreter->memory, text, sizeof(text));
  return success;
}

// Resolve every arithmetic operand from left to right, then use the same
// calculation and validation as runtime. Temporary argument storage is sized
// from the source rather than limited by `EVAL_ARG_CAPACITY`.
static bool evaluate_macro_numeric_function(
  Parser *parser,
  const MacroNode *node,
  NumericFunction function,
  const MacroBinding *bindings,
  uint32_t depth,
  MacroLiteral *result
) {
  size_t argc = 0;
  const MacroNode *first = node->first_child->next;
  for (const MacroNode *argument = first; argument != NULL; argument = argument->next) {
    if (argc >= (SIZE_MAX / sizeof(Datum)))
      return parser_fail(parser, "Parse-time numeric argument storage exceeds allocation limit");
    argc++;
  }

  Datum *args = NULL;
  if (argc != 0) {
    args = memory_allocate_initialized(&parser->interpreter->memory, argc, sizeof(*args));
    if (args == NULL)
      return parser_fail(parser, "Unable to allocate parse-time numeric arguments");
  }

  MacroLiteral operand = {0};
  char fail_msg[ERR_MSG_SIZE] = {'\0'};
  bool success = false;
  size_t index = 0;
  for (const MacroNode *argument = first; argument != NULL; argument = argument->next) {
    // Resolve the operand one level deeper. Even a variadic operation
    // resolves all its operands before the shared calculation runs.
    if (!resolve_condition_operand(parser, argument, bindings, depth + 1u, &operand))
      goto cleanup;

    Value value = macro_scalar_value(&operand.node);
    // A name has no runtime ValueType, so macro_scalar_value represents it
    // as TYPE_VOID for rejection by numeric validation. A string’s type is
    // enough for that validation; never retain its borrowed backing storage.
    args[index].kind = SYM_VARIABLE;
    if (value.type == TYPE_STRING)
      args[index].as.value.type = TYPE_STRING;
    else
      args[index].as.value = value;
    index++;
    clean_macro_literal(&parser->interpreter->memory, &operand);
  }

  Datum calculated = function(args, argc, &fail_msg);
  if (calculated.kind != SYM_VARIABLE) {
    parser_fail(parser, fail_msg);
    goto cleanup;
  }

  // Materialize the exact bits and generate canonical numeric spelling.
  // No decimal round trip is needed, even for infinity or NaN.
  ParseTimeValue value = parse_time_numeric_value(calculated.as.value);
  success = resolve_definition_value(parser, node, &value, result);
  goto cleanup;

  cleanup:
    clean_macro_literal(&parser->interpreter->memory, &operand);
    if (args != NULL) {
      memory_shred(&parser->interpreter->memory, args, argc * sizeof(*args));
      memory_deallocate(&parser->interpreter->memory, args);
    }
    memory_shred(&parser->interpreter->memory, fail_msg, sizeof(fail_msg));
    return success;
}

// Construct one owned parse-time string directly, without allocating runtime
// storage or retaining any resolved byte operands.
static bool construct_macro_string_from_chars(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  uint32_t depth,
  MacroLiteral *result
) {
  const MacroNode *first = node->first_child->next;
  size_t length = 0;
  for (const MacroNode *argument = first; argument != NULL; argument = argument->next) {
    // The final AST stores a u32 length; allocation also needs a terminator.
    if (length == UINT32_MAX || length == (SIZE_MAX - 1u))
      return parser_fail(parser, "(str-from-chars) resulting string is too long");
    length++;
  }

  char *text = memory_allocate(&parser->interpreter->memory, length + 1u); // +1 for `\0`.
  if (text == NULL)
    return parser_fail(parser, "(str-from-chars) unable to allocate resulting string");

  MacroLiteral operand = {0};
  char fail_msg[ERR_MSG_SIZE] = {'\0'};
  bool success = false;
  unsigned char *bytes = (unsigned char *)text;
  size_t index = 0;
  for (const MacroNode *argument = first; argument != NULL; argument = argument->next) {
    // Resolve each byte once, one recursive level below the constructor.
    if (!resolve_condition_operand(parser, argument, bindings, depth + 1u, &operand))
      goto cleanup;
    Datum byte = {
      .kind = SYM_VARIABLE,
      .as.value = macro_scalar_value(&operand.node),
    };
    if (!check_str_from_chars_byte(&byte, &fail_msg)) {
      memory_shred(&parser->interpreter->memory, &byte, sizeof(byte));
      parser_fail(parser, fail_msg);
      goto cleanup;
    }
    bytes[index] = (unsigned char)byte.as.value.as.u32;
    index++;
    memory_shred(&parser->interpreter->memory, &byte, sizeof(byte));
    clean_macro_literal(&parser->interpreter->memory, &operand);
  }

  // Transfer ownership only after every byte has been resolved and validated.
  text[length] = '\0';
  result->node = (MacroNode) {
    .kind = EXPR_STRING,
    .text = text,
    .text_length = length,
    .location = node->location,
  };
  result->owned_text = text;
  success = true;
  goto cleanup;

  cleanup:
    clean_macro_literal(&parser->interpreter->memory, &operand);
    if (!success) {
      memory_shred(&parser->interpreter->memory, text, length + 1u); // +1 for `\0`.
      memory_deallocate(&parser->interpreter->memory, text);
    }
    memory_shred(&parser->interpreter->memory, fail_msg, sizeof(fail_msg));
    return success;
}

// String queries and ranges read actual string bytes. Keep operands alive
// through the calculation and materialization of any borrowed string view.
static bool evaluate_macro_string_operation(
  Parser *parser,
  const MacroNode *node,
  NumericFunction function,
  const MacroBinding *bindings,
  uint32_t depth,
  MacroLiteral *result
) {
  // A range accepts at most three operands: a string, an index and a length.
  MacroLiteral operands[3] = {0};
  Datum args[3] = {0};
  char fail_msg[ERR_MSG_SIZE] = {'\0'};
  bool success = false;
  size_t argc = 0;
  const MacroNode *first = node->first_child->next;
  for (const MacroNode *argument = first; argument != NULL; argument = argument->next)
    argc++;

  // For invalid arity the shared function reports an error without reading
  // any arguments. Never write beyond the temporary operand slots.
  size_t max_argc = function == calculate_str_slice ? 3 : 2;
  if (argc <= max_argc) {
    size_t index = 0;
    for (const MacroNode *argument = first; argument != NULL; argument = argument->next) {
      // Resolve each operand one recursive level below the operation.
      if (!resolve_condition_operand(parser, argument, bindings, depth + 1u, &operands[index]))
        goto cleanup;
      args[index].kind = SYM_VARIABLE;
      args[index].as.value = macro_scalar_value(&operands[index].node);
      index++;
    }
  }

  Datum calculated = function(args, argc, &fail_msg);
  if (calculated.kind != SYM_VARIABLE) {
    parser_fail(parser, fail_msg);
    goto cleanup;
  }

  if (calculated.as.value.type == TYPE_STRING) {
    // Runtime views may point inside an operand and lack a trailing NUL.
    // Copy exactly the selected bytes into an independently owned literal
    // before cleaning the operands, including temporary nested strings.
    String string = calculated.as.value.as.string;
    result->node = (MacroNode) {
      .kind = EXPR_STRING,
      .location = node->location,
    };
    success = set_macro_literal_text(parser, result, string.data, string.length);
  } else {
    // Emit the same typed numeric value as runtime, with canonical spelling.
    ParseTimeValue value = parse_time_numeric_value(calculated.as.value);
    success = resolve_definition_value(parser, node, &value, result);
  }
  goto cleanup;

  cleanup:
    // The Datum strings borrow their bytes from the resolved literals.
    memory_shred(&parser->interpreter->memory, args, sizeof(args));
    for (size_t i = 0; i < (sizeof(operands) / sizeof(operands[0])); ++i)
      clean_macro_literal(&parser->interpreter->memory, &operands[i]);
    memory_shred(&parser->interpreter->memory, fail_msg, sizeof(fail_msg));
    return success;
}

// Resolve a name or string-valued expression, then look up its text as a key.
// E.g. `(get "foo")` looks up `foo` directly, while `(get target)`
// retrieves the key syntax from `target`. The caller selects inspection or
// reduction of the resulting binding.
static bool get_macro_value(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  uint32_t depth,
  MacroLiteralMode mode,
  MacroLiteral *result
) {
  const MacroNode *argument = node->first_child->next;
  if (argument == NULL || argument->next != NULL)
    return parser_fail(parser, "(get) expects exactly one parse-time expression");

  MacroLiteral key = {0};
  bool success = false;

  // Resolving the operand and the resulting reference each descends one
  // recursive level from this operation, subject to the same depth limit.
  // A supplied name is itself a valid lookup key. Inspect its syntax before
  // reducing an expression which computes the key.
  if (!resolve_macro_literal_impl(
    parser,
    argument,
    bindings,
    depth + 1u,
    "(get) expects a name or string value",
    MACRO_LITERAL_CLASSIFY_SYNTAX,
    &key
  )) goto cleanup;
  if (key.node.kind == EXPR_LIST || key.node.kind == MACRO_NODE_RAW_LIST) {
    // Do not invoke a captured macro (or select its child) a second time
    // merely because the resulting AST still needs reduction to a key.
    MacroLiteral reduced = {0};
    bool valid = resolve_macro_literal(
      parser,
      key.detached_syntax ? &key.node : argument,
      key.detached_syntax ? NULL : bindings,
      depth + 1u,
      "(get) expects a name or string value",
      &reduced
    );
    clean_macro_literal(&parser->interpreter->memory, &key);
    key = reduced;
    if (!valid) goto cleanup;
  }
  if (key.node.kind != EXPR_NAME && key.node.kind != EXPR_STRING) {
    parser_fail(parser, "(get) expects a name or string value");
    goto cleanup;
  }

  // The lookup uses NUL-terminated keys. Reject empty keys and embedded NULs
  // so that e.g. `"foo\0bar"` cannot accidentally look up `"foo"`.
  if (key.node.text_length == 0 || memchr(key.node.text, '\0', key.node.text_length) != NULL) {
    parser_fail(parser, "(get) key must be nonempty and contain no NUL bytes");
    goto cleanup;
  }

  // Reuse the resolved key’s NUL-terminated text for the ordered lookup.
  // This temporary reference is not emitted as a runtime name, so the key
  // need not fit the runtime symbol name limit.
  MacroNode reference = key.node;
  reference.kind = EXPR_NAME;
  reference.literal_name = false;
  reference.captured_argument = false;
  reference.location = node->location;
  if (
    find_visible_macro_binding(parser, bindings, reference.text) == NULL &&
    !parse_time_variable_is_defined(parser, bindings, reference.text)
  ) {
    parser_fail(parser, "(get) references an undefined parse-time name");
    goto cleanup;
  }

  success = resolve_macro_literal_impl(
    parser,
    &reference,
    bindings,
    depth + 1u,
    "(get) expects a parse-time value",
    mode,
    result
  );
  if (success) result->node.location = node->location;
  goto cleanup;

  cleanup:
    clean_macro_literal(&parser->interpreter->memory, &key);
    return success;
}

// Both expansion forms select the same visible binding. Only `expand-from`
// evaluates its key; keep the resulting string alive until lookup finishes.
static bool resolve_expansion_name(
  Parser *parser,
  const MacroNode *argument,
  const MacroBinding *bindings,
  uint32_t depth,
  bool indirect,
  MacroLiteral *key
) {
  if (indirect) {
    if (argument == NULL || argument->next != NULL)
      return parser_fail(parser, "(expand-from) expects exactly one string expression");
    if (!resolve_macro_literal(
      parser,
      argument,
      bindings,
      depth + 1u,
      "(expand-from) expects a string key",
      key
    )) return false;
    if (key->node.kind != EXPR_STRING)
      return parser_fail(parser, "(expand-from) expects a string key");
    if (
      key->node.text_length == 0 ||
      memchr(key->node.text, '\0', key->node.text_length) != NULL
    ) return parser_fail(parser, "(expand-from) key must be nonempty and contain no NUL bytes");
    // Convert only the temporary lookup node, not the stored key or target.
    key->node.kind = EXPR_NAME;
    key->node.literal_name = false;
    key->node.captured_argument = false;
    key->node.location = argument->location;
  } else {
    if (argument == NULL || argument->next != NULL || argument->kind != EXPR_NAME)
      return parser_fail(parser, "(expand) expects exactly one bound name");
    key->node = *argument;
  }
  key->node.next = NULL;
  if (
    find_visible_macro_binding(parser, bindings, key->node.text) == NULL &&
    !parse_time_variable_is_defined(parser, bindings, key->node.text)
  ) return parser_fail(
    parser,
    indirect
      ? "(expand-from) references an undefined parse-time name"
      : "(expand) references an undefined parse-time name"
  );
  return true;
}

// Follow the binding’s original environment, including when its value is a
// transformation that refers to an outer macro parameter.
static bool resolve_macro_literal_impl(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  uint32_t depth,
  const char *invalid_message,
  MacroLiteralMode mode,
  MacroLiteral *result
) {
  // Bound recursive descent through both expression operands and bindings.
  if (depth >= PARSER_MAX_DEPTH)
    return parser_fail(parser, "Maximum literal transformation depth exceeded");
  if (node == NULL) return parser_fail(parser, invalid_message);

  // Generated templates may already contain cloned actual arguments. Treat
  // these roots like live bindings when inspecting their syntax.
  if (node->captured_argument) {
    if (mode == MACRO_LITERAL_CLASSIFY_SYNTAX) mode = MACRO_LITERAL_CLASSIFY_ARGUMENT;
    bindings = NULL;
  }
  if (node->kind == EXPR_NAME && node->literal_name) {
    result->node = *node;
    return true;
  }

  if (node->kind == EXPR_NAME) {
    const MacroBinding *binding = find_visible_macro_binding(parser, bindings, node->text);
    if (binding != NULL) {
      return resolve_macro_literal_impl(
        parser,
        binding->value,
        binding->value_bindings,
        depth + 1u, // Follow one caller binding.
        invalid_message,
        mode == MACRO_LITERAL_CLASSIFY_SYNTAX
          ? MACRO_LITERAL_CLASSIFY_ARGUMENT
          : mode,
        result
      );
    }

    // A supplied bare name remains syntax unless it refers to a local binding.
    // Explicit inspection of a directly authored name still sees global values.
    if (
      mode == MACRO_LITERAL_CLASSIFY_ARGUMENT &&
      find_local_definition(parser, bindings, node->text) == NULL
    ) {
      result->node = *node;
      return true;
    }

    uint32_t visible_kind = parse_time_kind(parser, bindings, node->text);
    if (visible_kind == PARSE_TIME_MACRO_KIND || visible_kind == SYM_NATIVE_FUNCTION) {
      if (mode != MACRO_LITERAL_VALUE) {
        result->node = *node;
        return true;
      }
      return parser_fail(parser, invalid_message);
    }
    const SourceDefinition *definition = find_visible_source_definition(
      parser,
      bindings,
      node->text
    );
    if (definition != NULL && definition->defined && definition->syntax != NULL) {
      if (mode != MACRO_LITERAL_VALUE) {
        result->node = *definition->syntax;
        return true;
      }
      // A stored AST has its own substitution boundary. Reduction can follow
      // global definitions but must not capture the current macro’s parameters.
      return resolve_macro_literal_impl(
        parser,
        definition->syntax,
        NULL,
        depth + 1u,
        invalid_message,
        mode,
        result
      );
    }
    ParseTimeValue numeric = {0};
    const ParseTimeValue *value = find_unshadowed_initial_definition(parser, node->text, &numeric);
    if (value != NULL) return resolve_definition_value(parser, node, value, result);
  }
  if (node->kind == MACRO_NODE_RAW_LIST) {
    if (
      mode == MACRO_LITERAL_CLASSIFY_SYNTAX ||
      mode == MACRO_LITERAL_CLASSIFY_ARGUMENT
    ) {
      result->node = *node;
      return true;
    }
    return parser_fail(parser, invalid_message);
  }
  if (node->kind == EXPR_LIST) {
    // Inspect only explicit substitution or reduction wrappers in a supplied
    // list. Even resolving an arbitrary computed head could evaluate an
    // index or fail, which would violate syntax-only argument inspection.
    if (mode == MACRO_LITERAL_CLASSIFY_ARGUMENT) {
      const MacroNode *head = node->first_child;
      if (
        head == NULL ||
        head->kind != EXPR_NAME ||
        (
          strcmp(head->text, "descend") != 0 &&
          strcmp(head->text, "expand") != 0 &&
          strcmp(head->text, "expand-from") != 0 &&
          strcmp(head->text, "macro-get-arg") != 0 &&
          strcmp(head->text, "expr-get") != 0 &&
          strcmp(head->text, "expr-flatten-seq") != 0 &&
          strcmp(head->text, "expand-macro") != 0
        )
      ) {
        result->node = *node;
        return true;
      }
    }

    const MacroNode *original_head = node->first_child;
    if (
      original_head != NULL &&
      original_head->kind == EXPR_NAME &&
      parse_native_capability(original_head->text) != PARSE_NATIVE_NONE &&
      parse_time_kind(parser, bindings, original_head->text) != SYM_NATIVE_FUNCTION
    ) return parser_fail(parser, "Attempt to call a non-function parse-time binding");

    const MacroNode *head = NULL;
    if (!resolve_macro_argument_syntax(
      parser,
      node->first_child,
      bindings,
      depth,
      mode == MACRO_LITERAL_VALUE,
      &head
    )) return false;
    if (head != NULL && head->kind == EXPR_NAME) {
      const char *name = head->text;
      if (
        mode == MACRO_LITERAL_CLASSIFY_ARGUMENT &&
        strcmp(name, "descend") != 0 &&
        strcmp(name, "expand") != 0 &&
        strcmp(name, "expand-from") != 0 &&
        strcmp(name, "macro-get-arg") != 0 &&
        strcmp(name, "expr-get") != 0 &&
        strcmp(name, "expr-flatten-seq") != 0 &&
        strcmp(name, "expand-macro") != 0
      ) {
        result->node = *node;
        return true;
      }
      // Check the namespace before dispatching a native implementation. A
      // substituted function-name argument may designate a native function,
      // but an overridden native name must never reach its old implementation.
      const MacroNode *original = node->first_child;
      const char *lookup_name = name;
      if (
        original != NULL &&
        original->kind == EXPR_NAME &&
        parse_native_capability(original->text) != PARSE_NATIVE_NONE
      ) lookup_name = original->text;
      uint32_t kind = parse_time_kind(parser, bindings, lookup_name);
      ParseNativeCapability capability = parse_native_capability(name);
      if (
        kind != SYM_NATIVE_FUNCTION &&
        (kind != SYM_EMPTY || capability != PARSE_NATIVE_NONE) &&
        (mode == MACRO_LITERAL_VALUE || capability != PARSE_NATIVE_NONE)
      ) {
        char message[ERR_MSG_SIZE] = {0};
        snprintf(message, sizeof(message), "(%s) is not a parse-time function", lookup_name);
        bool failed = parser_fail(parser, message);
        memory_shred(&parser->interpreter->memory, message, sizeof(message));
        return failed;
      }
      if (kind == SYM_NATIVE_FUNCTION && capability == PARSE_NATIVE_STRUCTURAL) {
        char message[ERR_MSG_SIZE] = {0};
        snprintf(
          message,
          sizeof(message),
          "(%s) is not intended to be used inside parse-time expressions",
          name
        );
        bool failed = parser_fail(parser, message);
        memory_shred(&parser->interpreter->memory, message, sizeof(message));
        return failed;
      }
      if (strcmp(name, "expand-macro") == 0) {
        const MacroNode *syntax = NULL;
        if (!borrow_macro_expansion(parser, node, bindings, &syntax)) return false;
        MacroNode captured = *syntax;
        captured.next = NULL;
        if (mode != MACRO_LITERAL_VALUE) {
          result->node = captured;
          result->detached_syntax = true;
          return true;
        }
        // Explicit value consumers may reduce the output, but not in the
        // receiving macro’s binding environment.
        return resolve_macro_literal_impl(
          parser,
          &captured,
          NULL,
          depth + 1u,
          invalid_message,
          mode,
          result
        );
      }
      if (strcmp(name, "macro-get-arg") == 0) {
        const MacroNode *argument = NULL;
        const MacroBinding *argument_bindings = NULL;
        if (!select_macro_argument(
          parser,
          node,
          bindings,
          depth,
          &argument,
          &argument_bindings
        )) return false;
        // Resolve the selected syntax in its caller’s environment, preserving
        // value evaluation, or switch to argument syntax classification.
        return resolve_macro_literal_impl(
          parser,
          argument,
          argument_bindings,
          depth + 1u, // One level for the selected argument.
          invalid_message,
          mode == MACRO_LITERAL_CLASSIFY_SYNTAX
            ? MACRO_LITERAL_CLASSIFY_ARGUMENT
            : mode,
          result
        );
      }
      if (strcmp(name, "expr-get") == 0) {
        const MacroNode *child = NULL;
        if (!select_expression_child(parser, node, bindings, depth, &child)) return false;
        MacroNode selected = {0};
        if (!expression_child_syntax(parser, child, &selected)) return false;
        // Syntax inspection stops at the selected child, even if it is itself
        // a substitution wrapper. A value consumer may reduce it separately.
        if (mode != MACRO_LITERAL_VALUE) {
          result->node = selected;
          result->detached_syntax = true;
          memory_shred(&parser->interpreter->memory, &selected, sizeof(selected));
          return true;
        }
        bool success = resolve_macro_literal_impl(
          parser,
          &selected,
          NULL, // Do not capture names from the receiving macro.
          depth + 1u,
          invalid_message,
          mode,
          result
        );
        memory_shred(&parser->interpreter->memory, &selected, sizeof(selected));
        return success;
      }
      if (strcmp(name, "expr-flatten-seq") == 0) {
        const MacroNode *syntax = NULL;
        if (!borrow_flattened_expression(parser, node, bindings, depth, &syntax)) return false;
        MacroNode flattened = *syntax;
        flattened.next = NULL;
        if (mode != MACRO_LITERAL_VALUE) {
          result->node = flattened;
          result->detached_syntax = true;
          return true;
        }
        // Only a surrounding value consumer may reduce the transformed AST.
        return resolve_macro_literal_impl(
          parser,
          &flattened,
          NULL,
          depth + 1u,
          invalid_message,
          mode,
          result
        );
      }
      if (strcmp(name, "define-ref") == 0)
        return evaluate_macro_define_ref(parser, node, bindings, depth, result);
      if (strcmp(name, "expr-size") == 0 || strcmp(name, "expr-is-seq") == 0)
        return evaluate_macro_expression_query(
          parser,
          node,
          bindings,
          depth,
          strcmp(name, "expr-is-seq") == 0,
          result
        );
      if (strcmp(name, "expand") == 0 || strcmp(name, "expand-from") == 0) {
        MacroLiteral key = {0};
        bool success = resolve_expansion_name(
          parser,
          node->first_child->next,
          bindings,
          depth,
          strcmp(name, "expand-from") == 0,
          &key
        );
        if (success) success = resolve_macro_literal_impl(
          parser,
          &key.node,
          bindings,
          depth + 1u,
          invalid_message,
          mode == MACRO_LITERAL_VALUE ? mode : MACRO_LITERAL_CLASSIFY_SYNTAX,
          result
        );
        clean_macro_literal(&parser->interpreter->memory, &key);
        return success;
      }
      if (strcmp(name, "descend") == 0)
        return descend_macro_expression(parser, node, bindings, depth, result);
      if (strcmp(name, "str") == 0)
        return concatenate_macro_strings(parser, node, bindings, depth, result);
      if (strcmp(name, "str-from-chars") == 0)
        return construct_macro_string_from_chars(parser, node, bindings, depth, result);
      NumericFunction string_operation = NULL;
      if (strcmp(name, "str-len") == 0) string_operation = calculate_str_len;
      else if (strcmp(name, "str-size") == 0) string_operation = calculate_str_size;
      else if (strcmp(name, "str-char") == 0) string_operation = calculate_str_char;
      else if (strcmp(name, "str-slice") == 0) string_operation = calculate_str_slice;
      else if (strcmp(name, "str-take") == 0) string_operation = calculate_str_take;
      else if (strcmp(name, "str-drop") == 0) string_operation = calculate_str_drop;
      if (string_operation != NULL)
        return evaluate_macro_string_operation(
          parser,
          node,
          string_operation,
          bindings,
          depth,
          result
        );
      if (strcmp(name, "get") == 0)
        return get_macro_value(parser, node, bindings, depth, mode, result);
      if (strcmp(name, "has-env-var") == 0 || strcmp(name, "read-env-var") == 0)
        return evaluate_macro_environment_variable(
          parser,
          node,
          bindings,
          depth,
          strcmp(name, "read-env-var") == 0,
          result
        );
      if (strcmp(name, "type-of") == 0)
        return evaluate_macro_type_of(parser, node, bindings, depth, result);
      if (strcmp(name, "kind-of") == 0)
        return evaluate_macro_kind_of(parser, node, bindings, depth, result);
      if (
        strcmp(name, "type") == 0 ||
        strcmp(name, "show") == 0 ||
        strcmp(name, "stringify") == 0
      ) return transform_macro_literal(parser, node, name, bindings, depth, result);
      if (strcmp(name, "and") == 0 || strcmp(name, "or") == 0)
        return evaluate_macro_boolean_chain(
          parser,
          node,
          bindings,
          depth,
          strcmp(name, "and") == 0,
          result
        );
      ScalarComparison operation = macro_comparison_operation(name);
      if (operation != SCALAR_COMPARISON_NONE)
        return evaluate_macro_comparison(parser, node, operation, bindings, depth, result);
      NumericFunction numeric = find_numeric_function(name);
      if (numeric != NULL)
        return evaluate_macro_numeric_function(parser, node, numeric, bindings, depth, result);
    }
    if (
      mode == MACRO_LITERAL_CLASSIFY_SYNTAX ||
      mode == MACRO_LITERAL_CLASSIFY_ARGUMENT
    ) {
      // An ordinary runtime call is an expression, regardless of what
      // evaluating it would produce. Preserve its raw syntax.
      result->node = *node;
      return true;
    }
    return parser_fail(parser, invalid_message);
  }
  if (node->kind == MACRO_NODE_SYNTAX_ERROR) return parser_fail(parser, node->text);
  if (
    node->kind != EXPR_NAME &&
    node->kind != EXPR_STRING &&
    node->kind != EXPR_U32 &&
    node->kind != EXPR_I32 &&
    node->kind != EXPR_F32
  ) return parser_fail(parser, invalid_message);
  if (node->text == NULL) return parser_fail(parser, "Missing literal spelling");
  result->node = *node;
  return true;
}

// Ordinary parse-time evaluation never accepts a runtime call as a literal.
static bool resolve_macro_literal(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  uint32_t depth,
  const char *invalid_message,
  MacroLiteral *result
) {
  return resolve_macro_literal_impl(
    parser,
    node,
    bindings,
    depth,
    invalid_message,
    MACRO_LITERAL_VALUE,
    result
  );
}

// Resolve a directive’s name or path without emitting an expression. The
// caller retains the literal until its text has been consumed or copied.
static bool resolve_directive_string(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  const char *invalid,
  const char *invalid_bytes,
  MacroLiteral *literal
) {
  if (node == NULL) return parser_fail(parser, invalid);
  if (!resolve_macro_literal(parser, node, bindings, 0, invalid, literal)) return false;
  if (literal->node.kind != EXPR_STRING || literal->node.text == NULL)
    return parser_fail(parser, invalid);
  if (literal->node.text_length == 0 || strlen(literal->node.text) != literal->node.text_length)
    return parser_fail(parser, invalid_bytes);
  return true;
}

// All diagnostic forms consume their parse-time operands during parsing.
// A successful assertion emits nothing; both error forms always stop parsing.
static bool emit_macro_diagnostic(
  Parser *parser,
  const MacroNode *arguments,
  const MacroBinding *bindings,
  bool assertion,
  bool poly
) {
  bool should_fail = true;
  if (assertion) {
    if (arguments == NULL)
      return parser_fail(parser, "(macro-assert) expects at least 1 argument");

    // The first argument is the condition, not a message fragment. Resolve
    // it at the root of the parse-time evaluator (depth zero).
    bool truth;
    if (!resolve_macro_condition(
      parser,
      arguments,
      bindings,
      0,
      "(macro-assert) condition must be a numeric value",
      &truth
    )) return false;
    should_fail = !truth;
    arguments = arguments->next;
  } else if (arguments == NULL) return parser_fail(parser, "Parse-time error");

  const char *invalid =
    assertion
      ? "(macro-assert) message must be a parse-time string"
      : poly
        ? "(error-poly) expects literals or expressions"
        : "(error) arguments must be parse-time strings";
  char message[ERR_MSG_SIZE] = {'\0'};
  size_t used = 0;
  bool terminated = false;
  bool has_message = false;
  bool success = false;

  if (assertion && should_fail) {
    // Match runtime `assert`: a default failure message, with a colon and
    // space appended only when at least one fragment is nonempty.
    const char prefix[] = "(macro-assert) assertion failed";
    memcpy(message, prefix, sizeof(prefix)); // Includes `\0`.
    used = sizeof(prefix) - 1u; // -1 to exclude `\0` from the message length.
  }

  for (
    const MacroNode *argument = arguments;
    argument != NULL;
    argument = argument->next
  ) {
    MacroLiteral literal = {0};
    // Resolve each fragment exactly once, even after the diagnostic is full.
    // Polymorphic messages inspect syntax instead of reducing to a string.
    bool resolved =
      poly
        ? stringify_macro_operand(parser, argument, bindings, 0, "error-poly", invalid, &literal)
        : resolve_macro_literal(parser, argument, bindings, 0, invalid, &literal);
    if (!resolved) {
      clean_macro_literal(&parser->interpreter->memory, &literal);
      goto cleanup;
    }
    const MacroNode *value = &literal.node;
    if (value->kind != EXPR_STRING) {
      clean_macro_literal(&parser->interpreter->memory, &literal);
      parser_fail(parser, invalid);
      goto cleanup;
    }

    // Like runtime `assert` and `fail`, validate every fragment, including
    // successful assertions and fragments after truncation or an embedded NUL.
    if (!should_fail || terminated || value->text_length == 0) {
      clean_macro_literal(&parser->interpreter->memory, &literal);
      continue;
    }
    if (assertion && !has_message) {
      const char separator[] = ": ";
      memcpy(message + used, separator, sizeof(separator)); // Includes `\0`.
      used += sizeof(separator) - 1u; // -1 to exclude `\0` from the length.
      has_message = true;
    }

    const char *nul = memchr(value->text, '\0', value->text_length);
    size_t available = nul == NULL ? value->text_length : (size_t)(nul - value->text);
    size_t capacity = sizeof(message) - used - 1u; // -1 to reserve `\0`.
    size_t length = available < capacity ? available : capacity;
    memcpy(message + used, value->text, length);
    used += length;
    message[used] = '\0';
    terminated =
      nul != NULL ||
      used == (sizeof(message) - 1u); // -1 to exclude `\0`.
    clean_macro_literal(&parser->interpreter->memory, &literal);
  }

  if (should_fail) parser_fail(parser, message);
  else success = true;
  goto cleanup;

  cleanup:
    memory_shred(&parser->interpreter->memory, message, sizeof(message));
    return success;
}

// Process an instruction AST such as `(instruction "custom" n)` produced by
// `(macro "value" (args "n") (instruction "custom" n))`.
// Expanding it with `123` records the instruction `custom` and the numeric
// argument `123` in `ProgramMetadata`; it emits no runtime expression.
static bool emit_macro_instruction(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings
) {
  const MacroNode *name = node->first_child->next;
  const char *invalid_name = "(instruction) expects a parse-time string name";
  const char *invalid_arg = "(instruction) arguments must resolve to strings or numbers";
  MacroLiteral literal = {0};
  bool success = false;

  // Evaluate the name before registering metadata. The metadata owns a copy,
  // independent of definitions and the temporary literal storage.
  if (name == NULL) return parser_fail(parser, invalid_name);
  if (!resolve_macro_literal(parser, name, bindings, 0, invalid_name, &literal)) goto cleanup;
  if (literal.node.kind != EXPR_STRING) {
    parser_fail(parser, invalid_name);
    goto cleanup;
  }
  if (literal.node.text_length == 0 || strlen(literal.node.text) != literal.node.text_length) {
    parser_fail(parser, "(instruction) name must be nonempty and contain no null bytes");
    goto cleanup;
  }

  ProgramMetadata *metadata = parser->metadata;
  // The host may lock this policy before parsing. Otherwise apply the
  // instruction now, so subsequent parse-time allocations are protected too.
  if (
    strcmp(literal.node.text, "memory-shredding") == 0 ||
    strcmp(literal.node.text, "no-memory-shredding") == 0
  ) {
    if (name->next != NULL) {
      parser_fail(parser, "Memory shredding instructions take no arguments");
      goto cleanup;
    }
    MemoryState *memory = &parser->interpreter->memory;
    bool enabled = strcmp(literal.node.text, "memory-shredding") == 0;
    if (!request_memory_shredding(memory, enabled)) {
      parser_fail(parser, "Host does not provide memory shredding");
      goto cleanup;
    }
    metadata->memory.shredding_disabled = memory->shredding_disabled;
    if (parser->includes != NULL && parser->includes->registry != NULL)
      parser->includes->registry->memory.shredding_disabled = memory->shredding_disabled;
  }

  if (metadata->instructions_count >= SIZE_MAX) {
    parser_fail(parser, "Too many program instructions");
    goto cleanup;
  }
  ProgramInstruction *instruction = memory_allocate(
    &parser->interpreter->memory,
    sizeof(*instruction)
  );
  if (instruction == NULL) {
    parser_fail(parser, "Unable to allocate program instruction");
    goto cleanup;
  }
  *instruction = (ProgramInstruction) {0};
  // Link partial metadata immediately so parse-failure cleanup owns it.
  if (metadata->instructions_tail == NULL) metadata->instructions = instruction;
  else metadata->instructions_tail->next = instruction;
  metadata->instructions_tail = instruction;
  metadata->instructions_count++;
  if (!copy_macro_text(
    parser,
    literal.node.text,
    literal.node.text_length,
    &instruction->name
  )) goto cleanup;
  clean_macro_literal(&parser->interpreter->memory, &literal);

  if (parser->interpreter->storage.expression_source_locations != NULL) {
    instruction->has_source_location = true;
    instruction->source_location = node->location;
  }

  // Resolve each argument in encounter order. Names are not metadata values.
  for (const MacroNode *source = name->next; source != NULL; source = source->next) {
    if (!resolve_macro_literal(parser, source, bindings, 0, invalid_arg, &literal)) goto cleanup;
    const MacroNode *value = &literal.node;
    if (
      value->kind != EXPR_STRING &&
      value->kind != EXPR_U32 &&
      value->kind != EXPR_I32 &&
      value->kind != EXPR_F32
    ) {
      parser_fail(parser, invalid_arg);
      goto cleanup;
    }
    if (instruction->argc == SIZE_MAX) {
      parser_fail(parser, "Too many instruction arguments");
      goto cleanup;
    }
    ProgramMetadataArg *arg = memory_allocate(&parser->interpreter->memory, sizeof(*arg));
    if (arg == NULL) {
      parser_fail(parser, "Unable to allocate instruction argument");
      goto cleanup;
    }
    *arg = (ProgramMetadataArg) {0};
    if (instruction->args_tail == NULL) instruction->args = arg;
    else instruction->args_tail->next = arg;
    instruction->args_tail = arg;
    instruction->argc++;
    if (value->kind == EXPR_STRING) {
      char *copy = NULL;
      if (!copy_macro_text(parser, value->text, value->text_length, &copy)) goto cleanup;
      arg->value = (Value) {
        .type = TYPE_STRING,
        .as.string = {
          .data = copy,
          .base = copy,
          .length = value->text_length,
          .immutable_ref = true,
          .nul_terminated = true,
        },
      };
    } else if (value->kind == EXPR_U32) {
      arg->value = (Value) { .type = TYPE_U32, .as.u32 = value->data };
    } else if (value->kind == EXPR_I32) {
      arg->value.type = TYPE_I32;
      memcpy(&arg->value.as.i32, &value->data, sizeof(value->data));
    } else {
      arg->value.type = TYPE_F32;
      memcpy(&arg->value.as.f32, &value->data, sizeof(value->data));
    }
    clean_macro_literal(&parser->interpreter->memory, &literal);
  }

  // Computed include-once names obey the original placement restrictions.
  if (strcmp(instruction->name, "include-once") == 0) {
    if (instruction->argc != 0) {
      parser_fail(parser, "(instruction \"include-once\") takes no arguments");
      goto cleanup;
    }
    if (parser->depth != parser->file_base_depth || parser->has_source_expressions) {
      parser_fail(
        parser,
        "(instruction \"include-once\") must precede source expressions "
        "and includes at file top level"
      );
      goto cleanup;
    }
    if (!register_include_once(parser)) goto cleanup;
  }
  success = true;
  goto cleanup;

  cleanup:
    clean_macro_literal(&parser->interpreter->memory, &literal);
    return success;
}

static bool capture_definition_syntax(
  Parser *parser,
  const MacroNode *source,
  const MacroBinding *bindings,
  uint32_t depth,
  MacroNode **result
);

// Clone syntax for a macro definition generated by another macro. Parameters
// declared by the new macro shadow names bound in the outer expansion.
// Example: `(macro "generate" (args "n") (macro "inner" (args "x") (+ x n)))`.
// `(expand-macro "generate" 30)` clones the inner body as `(+ x 30)`.
// Its own parameter `x` stays an EXPR_NAME even if the outer macro binds `x`.
// The new definition owns the cloned nodes, independently of the caller’s AST.
static bool clone_macro_syntax(
  Parser *parser,
  const MacroNode *source,
  const MacroBinding *bindings,
  const MacroParameter *shadowed,
  uint32_t depth,
  MacroNode **result
) {
  if (depth >= PARSER_MAX_DEPTH)
    return parser_fail(parser, "Maximum definition syntax depth exceeded");
  if (source->captured_argument) {
    bindings = NULL;
    shadowed = NULL;
  }
  if (source->kind == EXPR_NAME && !source->literal_name) {
    // Preserve references to the new definition’s own formal parameters.
    bool shadowed_name = false;
    for (
      const MacroParameter *parameter = shadowed;
      parameter != NULL;
      parameter = parameter->next
    ) {
      if (strcmp(parameter->name, source->text) == 0) {
        shadowed_name = true;
        break;
      }
    }
    if (!shadowed_name) {
      const MacroBinding *binding = find_visible_macro_binding(parser, bindings, source->text);
      if (
        (binding != NULL && !binding->implicit_argc) ||
        (
          bindings != NULL &&
          !bindings->scope_only &&
          binding == NULL &&
          find_local_definition(parser, bindings, source->text) != NULL
        )
      ) {
        // Capture authored wrappers such as `descend` in the caller’s
        // environment now. The inserted AST is opaque to the generated macro.
        if (!capture_definition_syntax(parser, source, bindings, depth + 1u, result))
          return false;
        (*result)->captured_argument = true;
        return true;
      }
    }
  }
  // Clone this one node and its children, not its `next` sibling. The caller
  // constructs the sibling chain, so a substitution never consumes adjacent arguments.
  MacroNode *node = memory_allocate(&parser->interpreter->memory, sizeof(*node));
  if (node == NULL)
    return parser_fail(parser, "Unable to allocate macro expression");
  *node = (MacroNode) {
    .kind = source->kind,
    .data = source->data,
    .text_length = source->text_length,
    .location = source->location,
    .captured_argument = source->captured_argument,
    .literal_name = source->literal_name,
  };
  *result = node;
  if (source->text != NULL) {
    if (!copy_macro_text(parser, source->text, source->text_length, &node->text))
      return false;
  }
  MacroNode *tail = NULL;
  for (
    const MacroNode *child = source->first_child;
    child != NULL;
    child = child->next
  ) {
    MacroNode *copy = NULL;
    if (!clone_macro_syntax(
      parser,
      child,
      bindings,
      shadowed,
      depth + 1u,
      &copy
    )) {
      if (copy != NULL) {
        if (tail == NULL) node->first_child = copy;
        else tail->next = copy;
      }
      return false;
    }
    if (tail == NULL) node->first_child = copy;
    else tail->next = copy;
    tail = copy;
  }
  return true;
}

// Append transformed children to an owned list. Nested structural sequences
// are transparent, but ordinary lists are cloned with their boundaries intact.
static bool flatten_macro_children(
  Parser *parser,
  const MacroNode *children,
  uint32_t depth,
  MacroNode ***tail
);

// Clone one AST root without interpreting any of its stored syntax. Keeping
// this root separate from sibling processing preserves even singleton sequences.
static bool flatten_macro_syntax(
  Parser *parser,
  const MacroNode *source,
  uint32_t depth,
  MacroNode **result
) {
  if (depth >= PARSER_MAX_DEPTH)
    return parser_fail(parser, "Maximum expression flattening depth exceeded");
  if (source->kind != EXPR_LIST && source->kind != MACRO_NODE_RAW_LIST)
    return clone_macro_syntax(parser, source, NULL, NULL, depth, result);

  bool sequence = macro_expression_is_sequence(source);
  MacroNode root = *source;
  root.first_child = NULL;
  if (!clone_macro_syntax(parser, &root, NULL, NULL, depth, result)) return false;
  MacroNode **tail = &(*result)->first_child;
  const MacroNode *children = source->first_child;
  if (sequence) {
    // Preserve the root sequence marker; only its payload may be spliced.
    if (!clone_macro_syntax(parser, children, NULL, NULL, depth + 1u, tail)) return false;
    tail = &(*tail)->next;
    children = children->next;
  }
  if (!flatten_macro_children(parser, children, depth + 1u, &tail)) return false;

  // Splicing a sequence in an ordinary list’s head position may expose a
  // name `seq`. Do not accidentally turn that ordinary list into a splice.
  if (!sequence && macro_expression_is_sequence(*result))
    (*result)->first_child->literal_name = true;
  return true;
}

static bool flatten_macro_children(
  Parser *parser,
  const MacroNode *children,
  uint32_t depth,
  MacroNode ***tail
) {
  for (
    const MacroNode *child = children;
    child != NULL;
    child = child->next
  ) {
    // Bound descent through removed wrappers too, not just retained lists.
    if (depth >= PARSER_MAX_DEPTH)
      return parser_fail(parser, "Maximum expression flattening depth exceeded");
    if (macro_expression_is_sequence(child)) {
      if (!flatten_macro_children(parser, child->first_child->next, depth + 1u, tail))
        return false;
    } else {
      // Attach partial clones immediately so the root owner can free them
      // if an allocation fails anywhere in the subtree.
      if (!flatten_macro_syntax(parser, child, depth, *tail)) return false;
      *tail = &(**tail)->next;
    }
  }
  return true;
}

static bool flatten_expression_sequences(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  uint32_t depth,
  MacroNode **result
) {
  const MacroNode *argument = node->first_child->next;
  if (argument == NULL || argument->next != NULL)
    return parser_fail(parser, "(expr-flatten-seq) expects exactly one argument");

  MacroLiteral expression = {0};
  bool success = inspect_expression_list(
    parser,
    argument,
    bindings,
    depth + 1u, // Inspect the operand without reducing its AST.
    "expr-flatten-seq",
    &expression
  );
  if (success) success = flatten_macro_syntax(parser, &expression.node, depth, result);
  clean_macro_literal(&parser->interpreter->memory, &expression);
  if (!success) {
    free_macro_nodes(&parser->interpreter->memory, *result);
    *result = NULL;
  }
  return success;
}

// Register a `(macro …)` AST produced by an outer expansion rather than by
// reading source characters. E.g. expanding `generate` with `30` registers
// `(macro "inner" (args "x") (+ x 30))`, using the example above.
// No expression is emitted now; a later `(expand-macro "inner" 12)` emits `(+ 12 30)`.
static bool emit_macro_definition(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings
) {
  const MacroNode *name = node->first_child->next;
  MacroLiteral literal = {0};
  bool valid = resolve_directive_string(
    parser,
    name,
    bindings,
    "Macro name must resolve to a string",
    "Macro name must be nonempty and contain no null bytes",
    &literal
  );
  if (!valid) {
    clean_macro_literal(&parser->interpreter->memory, &literal);
    return false;
  }
  // The list children are `macro`, `"inner"`, `(args "x")`, then `(+ x n)`.
  // The signature must be headed by the unquoted name `args` or `var-args`.
  const MacroNode *signature = name->next;
  if (
    signature == NULL ||
    signature->kind != EXPR_LIST ||
    signature->first_child == NULL ||
    signature->first_child->kind != EXPR_NAME ||
    (
      strcmp(signature->first_child->text, "args") != 0 &&
      strcmp(signature->first_child->text, "var-args") != 0
    )
  ) {
    clean_macro_literal(&parser->interpreter->memory, &literal);
    return parser_fail(
      parser,
      "(macro) requires an (args …) declaration or a (var-args …) declaration"
    );
  }

  MacroDefinition *definition = memory_allocate(&parser->interpreter->memory, sizeof(*definition));
  if (definition == NULL) {
    clean_macro_literal(&parser->interpreter->memory, &literal);
    return parser_fail(parser, "Unable to allocate macro definition");
  }
  *definition = (MacroDefinition) {
    .location = node->location,
    .variadic = strcmp(signature->first_child->text, "var-args") == 0,
  };
  if (parser->macros->last == NULL) parser->macros->first = definition;
  else parser->macros->last->next = definition;
  parser->macros->last = definition;
  bool copied = copy_macro_text(
    parser,
    literal.node.text,
    literal.node.text_length,
    &definition->name
  );
  clean_macro_literal(&parser->interpreter->memory, &literal);
  if (!copied) return false;

  // Build formal parameters from the string nodes after the `args` head.
  // In `(args "x" "y")`, only `x` and `y` enter the parameter list.
  MacroParameter *tail = NULL;
  for (
    const MacroNode *parameter_node = signature->first_child->next;
    parameter_node != NULL;
    parameter_node = parameter_node->next
  ) {
    if (
      parameter_node->kind != EXPR_STRING ||
      parameter_node->text == NULL ||
      parameter_node->text_length == 0 ||
      parameter_node->text_length >= SYMBOL_NAME_SIZE ||
      strlen(parameter_node->text) != parameter_node->text_length
    ) return parser_fail(parser, "Macro parameter must be a valid literal string name");
    for (
      const MacroParameter *previous = definition->parameters;
      previous != NULL;
      previous = previous->next
    ) {
      if (strcmp(previous->name, parameter_node->text) == 0)
        return parser_fail(parser, "Duplicate macro parameter");
    }
    MacroParameter *parameter = memory_allocate(&parser->interpreter->memory, sizeof(*parameter));
    if (parameter == NULL)
      return parser_fail(parser, "Unable to allocate macro parameter");
    *parameter = (MacroParameter) {0};
    if (tail == NULL) definition->parameters = parameter;
    else tail->next = parameter;
    tail = parameter;

    if (!copy_macro_text(
      parser,
      parameter_node->text,
      parameter_node->text_length,
      &parameter->name
    ))
      return false;

    definition->parameter_count++;
  }

  // Clone each expression following `(args …)`, substituting outer arguments
  // but preserving names shadowed by the newly declared parameters.
  // A generated macro has its own implicit argc, not the generator’s count.
  // Treat that name as shadowed even when it has no named parameters.
  MacroParameter implicit = { .name = "argc", .next = definition->parameters };
  MacroNode *body_tail = NULL;
  for (
    const MacroNode *body = signature->next;
    body != NULL;
    body = body->next
  ) {
    MacroNode *copy = NULL;
    if (!clone_macro_syntax(parser, body, bindings, &implicit, 0, &copy)) {
      if (copy != NULL) {
        if (body_tail == NULL) definition->body = copy;
        else body_tail->next = copy;
      }
      return false;
    }
    if (body_tail == NULL) definition->body = copy;
    else body_tail->next = copy;
    body_tail = copy;
  }
  return publish_macro(parser, definition);
}

static bool emit_macro_node(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  const MacroExpansionFrame *active,
  ParsedExpressions *result
);

static bool emit_macro_node_impl(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  const MacroExpansionFrame *active,
  ParsedExpressions *result,
  bool opaque
);

static bool emit_stored_syntax(
  Parser *parser,
  const MacroNode *node,
  const MacroExpansionFrame *active,
  ParsedExpressions *result
) {
  return emit_macro_node_impl(parser, node, NULL, active, result, true);
}

// Emit a transparent parse-time body from `seq`, a selected parse-time
// condition, or a loop. Each child may contribute zero or more siblings.
// Keep the runtime-list depth unchanged so neither construct creates a scope
// nor changes the include-once placement rule. Count the wrapper separately
// to bound recursive expansion, including nesting with ordinary lists.
static bool emit_macro_splice(
  Parser *parser,
  const MacroNode *body,
  const MacroBinding *bindings,
  const MacroExpansionFrame *active,
  ParsedExpressions *result
) {
  if (parser->depth >= (PARSER_MAX_DEPTH - parser->splice_depth))
    return parser_fail(parser, "Maximum nesting depth exceeded");

  parser->splice_depth++;
  bool success = true;
  for (
    const MacroNode *child = body;
    child != NULL;
    child = child->next
  ) {
    // Preserve the caller’s bindings and expansion trace for each child.
    ParsedExpressions added = { .first = EXPR_NONE, .last = EXPR_NONE };
    if (!emit_macro_node(parser, child, bindings, active, &added)) {
      success = false;
      break;
    }
    append_expressions(parser->interpreter, result, added);
  }
  parser->splice_depth--;
  return success;
}

// Select exactly one raw branch. Its sibling link may point to the excluded
// branch, so detach that link in a borrowed copy before splicing the result.
// This keeps the original syntax and its ownership unchanged.
static bool emit_macro_if(
  Parser *parser,
  const MacroNode *arguments,
  const MacroBinding *bindings,
  const MacroExpansionFrame *active,
  ParsedExpressions *result
) {
  const MacroNode *then_branch = arguments != NULL ? arguments->next : NULL;
  const MacroNode *else_branch = then_branch != NULL ? then_branch->next : NULL;
  if (then_branch == NULL || (else_branch != NULL && else_branch->next != NULL))
    return parser_fail(parser, "(macro-if) expects 2 or 3 arguments");

  // Evaluate the condition once, starting at the parse-time evaluator’s root.
  // Neither branch is resolved before this decision.
  bool truth;
  if (!resolve_macro_condition(
    parser,
    arguments,
    bindings,
    0,
    "(macro-if) condition must be a numeric value",
    &truth
  )) return false;

  const MacroNode *selected = truth ? then_branch : else_branch;
  if (selected == NULL) return true;
  MacroNode branch = *selected;
  branch.next = NULL;
  return emit_macro_splice(parser, &branch, bindings, active, result);
}

// Resolve the repeat count once, retaining only its numeric value. A later
// definition replacement must not affect the number of remaining iterations.
static bool resolve_macro_repeat_count(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  uint32_t *count
) {
  MacroLiteral operand = {0};
  bool success = false;
  if (!resolve_condition_operand(parser, node, bindings, 0, &operand)) goto cleanup;
  if (operand.node.kind != EXPR_U32) {
    parser_fail(parser, "(macro-repeat) count must be a u32 value");
    goto cleanup;
  }
  *count = operand.node.data;
  success = true;
  goto cleanup;

  cleanup:
    clean_macro_literal(&parser->interpreter->memory, &operand);
    return success;
}

// Expand the original body anew on every iteration. Neither loop introduces
// a runtime scope or a macro invocation. In particular, deferred registrations
// keep the caller’s owner, and definition changes survive each iteration.
static bool emit_macro_loop(
  Parser *parser,
  const MacroNode *arguments,
  const MacroBinding *bindings,
  const MacroExpansionFrame *active,
  bool repeat,
  ParsedExpressions *result
) {
  const MacroNode *body = arguments != NULL ? arguments->next : NULL;
  if (body == NULL)
    return parser_fail(
      parser,
      repeat
        ? "(macro-repeat) expects a count and at least one body expression"
        : "(macro-while) expects a condition and at least one body expression"
    );

  uint32_t remaining = 0;
  if (repeat && !resolve_macro_repeat_count(parser, arguments, bindings, &remaining))
    return false;

  // Body emission may move the parser’s diagnostic position. Restore the
  // loop’s call site before each condition check, including the final one.
  size_t position = parser->position;
  size_t line = parser->line;
  size_t column = parser->column;
  for (;;) {
    if (repeat) {
      if (remaining == 0) return true;
      remaining--;
    } else {
      parser->position = position;
      parser->line = line;
      parser->column = column;
      bool truth;
      if (!resolve_macro_condition(
        parser,
        arguments,
        bindings,
        0,
        "(macro-while) condition must be a numeric value",
        &truth
      )) return false;
      if (!truth) return true;
    }

    // The splice helper restores its nesting depth after each iteration.
    // Reuse the borrowed body and append directly to the accumulated range;
    // only emitted expressions and temporary values need new storage.
    if (!emit_macro_splice(parser, body, bindings, active, result)) return false;
  }
}

// Release one registration, including any partially cloned syntax. Bindings
// and expansion traces remain owned by the invocation and source registry.
static void free_macro_defer(const MemoryState *memory, MacroDeferredRegistration *registration) {
  free_macro_nodes(memory, registration->body);
  memory_shred(memory, registration, sizeof(*registration));
  memory_deallocate(memory, registration);
}

static void clear_macro_defers(const MemoryState *memory, MacroDeferScope *scope) {
  while (scope->first != NULL) {
    MacroDeferredRegistration *registration = scope->first;
    scope->first = registration->next;
    free_macro_defer(memory, registration);
  }
}

// Register a delayed splice such as `(macro-defer (undefine key))`. Copy raw
// syntax without substituting parameters: the value of `key` may change before
// the invocation exits. In particular, syntax from an included file may be
// freed before this registration runs.
static bool register_macro_defer(
  Parser *parser,
  const MacroNode *body,
  const MacroBinding *bindings,
  const MacroExpansionFrame *active
) {
  if (active == NULL || active->defer_scope == NULL)
    return parser_fail(parser, "(macro-defer) requires an active macro expansion");
  MacroDeferScope *scope = active->defer_scope;
  if (scope->exiting)
    return parser_fail(parser, "(macro-defer) cannot register while the macro is exiting");
  if (body == NULL) return true;

  MacroDeferredRegistration *registration = memory_allocate(
    &parser->interpreter->memory,
    sizeof(*registration)
  );
  if (registration == NULL)
    return parser_fail(parser, "Unable to allocate macro defer registration");
  *registration = (MacroDeferredRegistration) {
    .bindings = bindings,
    .frame = *active,
  };

  // Clone siblings in source order. The cloning helper copies one subtree
  // at a time; NULL bindings deliberately prevent early substitution.
  MacroNode **tail = &registration->body;
  for (const MacroNode *child = body; child != NULL; child = child->next) {
    if (!clone_macro_syntax(parser, child, NULL, NULL, 0, tail)) {
      free_macro_defer(&parser->interpreter->memory, registration);
      return false;
    }
    tail = &(*tail)->next;
  }

  // Publish only the fully constructed registration. Each block is one LIFO
  // entry, rather than reversing its individual expressions.
  registration->next = scope->first;
  scope->first = registration;
  return true;
}

// Run deferred blocks after the body, while its bindings are still alive.
// If a block fails, stop immediately; the caller frees this registration and
// all remaining ones without expanding any further syntax.
static bool emit_macro_defers(
  Parser *parser,
  MacroDeferScope *scope,
  ParsedExpressions *result
) {
  scope->exiting = true;
  while (scope->first != NULL) {
    MacroDeferredRegistration *registration = scope->first;
    if (!emit_macro_splice(
      parser,
      registration->body,
      registration->bindings,
      &registration->frame,
      result
    )) return false;
    scope->first = registration->next;
    free_macro_defer(&parser->interpreter->memory, registration);
  }
  return true;
}

// Preserve expansion sites while unwinding parser errors. The innermost site
// is appended first; source registry buffers remain owned by the host.
// For a failing inner expansion called from an outer macro, append the
// inner call site before the outer one while `expand_macro()` returns false.
static void record_macro_parse_trace(
  Parser *parser,
  ExpressionSourceLocation site
) {
  if (
    parser->diagnostic == NULL ||
    parser->diagnostic->macro_trace_truncated ||
    parser->includes == NULL ||
    parser->includes->registry == NULL
  )
    return;

  const SourceFile *source = get_source_file(
    parser->includes->registry,
    site.source_id
  );
  if (source == NULL) return;
  ParseDiagnostic *diagnostic = parser->diagnostic;
  size_t used = strlen(diagnostic->macro_trace);
  int written = snprintf(
    diagnostic->macro_trace + used,
    sizeof(diagnostic->macro_trace) - used,
    "Expanded from %s:%" PRIu32 ":%" PRIu32 "\n",
    source->path,
    site.line,
    site.column
  );
  if (written < 0 || (size_t)written >= (sizeof(diagnostic->macro_trace) - used)) {
    diagnostic->macro_trace[used] = '\0';
    diagnostic->macro_trace_truncated = true;
  }
}

// An expansion invocation retains parameter bindings pointing into syntax
// trees owned by its caller. No argument is evaluated, copied as text, or
// inserted into the final expression table until substitution occurs.
// Example: `(macro "foo" (args "a" "b") (* a 2) (+ b 5))` and
// `(expand-macro "foo" 20 30)` bind `a` -> `20`, `b` -> `30`, then emit
// `(* 20 2)` and `(+ 30 5)` as siblings, not as children of a wrapper call.
// Remove exact registered names after user defers, even on failure. No new
// allocation may be required during cleanup. Explicitly replacing a mangled
// name with a macro does not escape its invocation’s cleanup.
static void clear_macro_locals(Parser *parser, MacroDeferScope *scope) {
  const MemoryState *memory = &parser->interpreter->memory;
  while (scope->locals != NULL) {
    MacroLocalDefinition *local = scope->locals;
    scope->locals = local->next;
    retire_macro(parser, local->name);
    SourceDefinition **link = &parser->definitions->source;
    while (*link != NULL && strcmp((*link)->name, local->name) != 0)
      link = &(*link)->next;
    if (*link != NULL) {
      SourceDefinition *definition = *link;
      ParseTimeValue numeric = {0};
      if (find_initial_definition(parser->definitions, local->name, &numeric) != NULL) {
        // Preserve the usual undefine mask if a host key collided with ours.
        if (definition->syntax != NULL && source_definition_is_protected(parser, definition)) {
          definition->syntax->next = parser->macros->temporary_syntax;
          parser->macros->temporary_syntax = definition->syntax;
        } else {
          free_macro_nodes(memory, definition->syntax);
        }
        definition->syntax = NULL;
        definition->defined = false;
        definition->generation = 0;
      } else {
        *link = definition->next;
        release_source_definition(parser, definition);
      }
    }
    memory_shred(memory, local, local->size);
    memory_deallocate(memory, local);
  }
}

static bool expand_macro_bound(
  Parser *parser,
  MacroDefinition *definition,
  const MacroNode *arguments,
  const MacroBinding *caller_bindings,
  const MacroArgumentScope *argument_scopes,
  ExpressionSourceLocation call_location,
  const MacroExpansionFrame *active,
  ParsedExpressions *result
) {
  // Count normalized actuals. Ordinary lists still count as one argument;
  // explicit argument splices have already been replaced with their children.
  size_t count = 0;
  for (
    const MacroNode *argument = arguments;
    argument != NULL;
    argument = argument->next
  ) {
    count++;
  }
  if (
    count < definition->parameter_count ||
    (!definition->variadic && count != definition->parameter_count)
  ) return parser_fail(parser, "Macro argument count mismatch");
  if (count > UINT32_MAX) return parser_fail(parser, "Macro argument count exceeds UINT32_MAX");

  // The identifier belongs to this invocation, not the macro or stack depth.
  // Included files and nested calls share the same parse-local counter.
  if (parser->definitions->macro_invocation_counter >= UINT64_MAX)
    return parser_fail(parser, "Macro invocation identifier exhausted");
  parser->definitions->macro_invocation_counter++;
  definition->active_count++;
  MacroDeferScope defer_scope = {0};
  snprintf(
    defer_scope.local_prefix,
    sizeof(defer_scope.local_prefix),
    "_LOCAL_%" PRIu64 "_",
    parser->definitions->macro_invocation_counter
  );
  defer_scope.include_bindings = (MacroBinding) {
    .scope = &defer_scope,
    .scope_only = true,
  };
  // Keep the implicit count and the actual argument sequence alive until
  // all deferred expressions have been expanded. Named bindings precede
  // this stack-owned tail, so an explicit `argc` parameter shadows it.
  char argc_text[sizeof("4294967295")] = {0}; // Full u32 spelling, including `\0`.
  int argc_length = snprintf(argc_text, sizeof(argc_text), "%" PRIu32, (uint32_t)count);
  MacroNode argc_node = {
    .kind = EXPR_U32,
    .data = (uint32_t)count,
    .text = argc_text,
    .text_length = (size_t)argc_length,
    .location = call_location,
  };
  MacroBinding implicit = {
    .name = "argc",
    .scope = &defer_scope,
    .value = &argc_node,
    .generation = parser->definitions->generation,
    .value_bindings = caller_bindings,
    .implicit_argc = true,
    .arguments = arguments,
    .argument_count = count,
    .argument_scopes = argument_scopes,
  };
  // Pair the formal names with their actual ASTs. Each binding borrows the
  // caller’s environment so forwarding a name preserves its local scope.
  MacroBinding *bindings = &implicit;
  bool success = false;
  const MacroParameter *parameter = definition->parameters;
  const MacroNode *argument = arguments;
  const MacroArgumentScope *argument_scope = argument_scopes;
  while (parameter != NULL) {
    MacroBinding *binding = memory_allocate(&parser->interpreter->memory, sizeof(*binding));
    if (binding == NULL) {
      parser_fail(parser, "Unable to allocate macro binding");
      goto fail;
    }
    *binding = (MacroBinding) {
      .name = parameter->name,
      .scope = &defer_scope,
      .value = argument,
      .generation = parser->definitions->generation,
      .value_bindings = argument_scope != NULL ? argument_scope->bindings : caller_bindings,
      .next = bindings,
    };
    bindings = binding;
    parameter = parameter->next;
    argument = argument->next;
    if (argument_scope != NULL) argument_scope = argument_scope->next;
  }

  // Record this invocation’s call and definition locations. All ordinary
  // expressions emitted in this invocation can share this registry-owned trace;
  // a nested invocation creates its own trace linked to this one.
  const MacroExpansionTrace *trace = active != NULL ? active->trace : NULL;
  if (
    parser->capture == NULL &&
    parser->interpreter->storage.expression_source_locations != NULL &&
    parser->includes != NULL &&
    parser->includes->registry != NULL
  ) {
    trace = register_macro_expansion_trace(
      parser->includes->registry,
      parser->interpreter->storage.expression_capacity,
      call_location,
      definition->location,
      trace
    );
    if (trace == NULL) {
      parser_fail(parser, "Unable to allocate macro expansion trace");
      goto fail;
    }
  }

  MacroExpansionFrame expansion = {
    .macro = definition,
    .previous = active,
    .trace = trace,
    .defer_scope = &defer_scope,
  };
  defer_scope.frame = &expansion;
  *result = (ParsedExpressions) { .first = EXPR_NONE, .last = EXPR_NONE };
  // Emit every body expression in order and splice its result into the output.
  // A body containing `(* a 2)` and `(+ b 5)` emits two sibling ranges; an
  // instruction, definition or unselected condition may emit an empty range.
  const MacroNode *body = definition->body;
  while (body != NULL) {
    ParsedExpressions added = { .first = EXPR_NONE, .last = EXPR_NONE };
    if (!emit_macro_node(parser, body, bindings, &expansion, &added)) goto fail;
    append_expressions(parser->interpreter, result, added);
    body = body->next;
  }

  // Deferred splices append to this invocation’s output, not to the list in
  // which they were registered. Late lookup uses the still-active bindings.
  if (!emit_macro_defers(parser, &defer_scope, result)) goto fail;

  // The definition and actual arguments still belong to their original owners.
  success = true;
  goto cleanup;

  fail:
    // Fatal parse errors discard pending operations before releasing bindings.
    clear_macro_defers(&parser->interpreter->memory, &defer_scope);
    record_macro_parse_trace(parser, call_location);
    goto cleanup;

  cleanup:
    clear_macro_locals(parser, &defer_scope);
    memory_shred(&parser->interpreter->memory, &defer_scope, sizeof(defer_scope));
    while (bindings != &implicit) {
      MacroBinding *next = bindings->next;
      memory_shred(&parser->interpreter->memory, bindings, sizeof(*bindings));
      memory_deallocate(&parser->interpreter->memory, bindings);
      bindings = next;
    }
    memory_shred(&parser->interpreter->memory, &implicit, sizeof(implicit));
    memory_shred(&parser->interpreter->memory, &argc_node, sizeof(argc_node));
    memory_shred(&parser->interpreter->memory, argc_text, sizeof(argc_text));
    definition->active_count--;
    reclaim_retired_macros(&parser->interpreter->memory, parser->macros);
    return success;
}

// Only an authored, immediate actual argument is an argument splice. A raw
// Confetti list or a literal name with the same spelling is ordinary syntax.
static bool is_macro_argument_splice(const MacroNode *node) {
  const MacroNode *head = node->first_child;
  return (
    node->kind == EXPR_LIST &&
    !node->captured_argument &&
    head != NULL &&
    head->kind == EXPR_NAME &&
    !head->literal_name &&
    strcmp(head->text, "macro-splice") == 0
  );
}

// Resolve the sequence itself, not its children. Following a live argument
// must preserve its caller’s environment; inspecting stored or captured AST
// must not accidentally bind its names in the receiving macro.
static bool resolve_argument_splice(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  uint32_t depth,
  MacroLiteral *sequence,
  const MacroBinding **child_bindings,
  bool *opaque
) {
  if (depth >= PARSER_MAX_DEPTH)
    return parser_fail(parser, "Maximum argument splice depth exceeded");
  if (node->captured_argument) {
    bindings = NULL;
    *opaque = true;
  }
  if (macro_expression_is_sequence(node)) {
    sequence->node = *node;
    *child_bindings = bindings;
    return true;
  }
  if (node->kind == EXPR_NAME && !node->literal_name && !node->captured_argument) {
    const MacroBinding *binding = find_visible_macro_binding(parser, bindings, node->text);
    if (binding != NULL) return resolve_argument_splice(
      parser,
      binding->value,
      binding->value_bindings,
      depth + 1u,
      sequence,
      child_bindings,
      opaque
    );
  }
  if (node->kind == EXPR_LIST && !node->captured_argument) {
    const MacroNode *head = node->first_child;
    if (head != NULL && head->kind == EXPR_NAME && !head->literal_name) {
      if (strcmp(head->text, "macro-get-arg") == 0) {
        if (parse_time_kind(parser, bindings, head->text) != SYM_NATIVE_FUNCTION)
          return parser_fail(parser, "Attempt to call a non-function parse-time binding");
        const MacroNode *argument = NULL;
        const MacroBinding *caller = NULL;
        if (!select_macro_argument(parser, node, bindings, depth, &argument, &caller))
          return false;
        return resolve_argument_splice(
          parser,
          argument,
          caller,
          depth + 1u,
          sequence,
          child_bindings,
          opaque
        );
      }
      if (strcmp(head->text, "expand") == 0) {
        if (parse_time_kind(parser, bindings, head->text) != SYM_NATIVE_FUNCTION)
          return parser_fail(parser, "Attempt to call a non-function parse-time binding");
        const MacroNode *name = head->next;
        if (name == NULL || name->next != NULL || name->kind != EXPR_NAME)
          return parser_fail(parser, "(expand) expects exactly one bound name");
        return resolve_argument_splice(
          parser,
          name,
          bindings,
          depth + 1u,
          sequence,
          child_bindings,
          opaque
        );
      }
      if (strcmp(head->text, "expand-from") == 0) {
        if (parse_time_kind(parser, bindings, head->text) != SYM_NATIVE_FUNCTION)
          return parser_fail(parser, "Attempt to call a non-function parse-time binding");
        MacroLiteral key = {0};
        bool success = resolve_expansion_name(
          parser,
          head->next,
          bindings,
          depth,
          true,
          &key
        );
        if (success) success = resolve_argument_splice(
          parser,
          &key.node,
          bindings,
          depth + 1u,
          sequence,
          child_bindings,
          opaque
        );
        clean_macro_literal(&parser->interpreter->memory, &key);
        return success;
      }
    }
  }
  // Other inspectors can supply a stored, selected or captured sequence.
  // Their result has no live argument environment of its own.
  *child_bindings = NULL;
  *opaque = true;
  if (!inspect_macro_operand(
    parser,
    node,
    bindings,
    depth,
    "macro-splice",
    "(macro-splice) expects a structural seq operand",
    sequence
  )) return false;
  if (!macro_expression_is_sequence(&sequence->node))
    return parser_fail(parser, "(macro-splice) expects a structural seq operand");
  return true;
}

// Clone exactly one actual, leaving its siblings to the caller. The separate
// scope chain is temporary and never becomes part of a persistent syntax AST.
static bool append_spliced_argument(
  Parser *parser,
  const MacroNode *source,
  const MacroBinding *bindings,
  bool opaque,
  MacroNode ***tail,
  MacroArgumentScope ***scope_tail
) {
  MacroNode *copy = NULL;
  if (!clone_macro_syntax(parser, source, NULL, NULL, 0, &copy)) {
    free_macro_nodes(&parser->interpreter->memory, copy);
    return false;
  }
  **tail = copy;
  *tail = &copy->next;
  if (opaque) copy->captured_argument = true;
  MacroArgumentScope *scope = memory_allocate(&parser->interpreter->memory, sizeof(*scope));
  if (scope == NULL) return parser_fail(parser, "Unable to allocate macro argument scope");
  *scope = (MacroArgumentScope) { .bindings = bindings };
  **scope_tail = scope;
  *scope_tail = &scope->next;
  return true;
}

static bool expand_macro(
  Parser *parser,
  MacroDefinition *definition,
  const MacroNode *arguments,
  const MacroBinding *caller_bindings,
  ExpressionSourceLocation call_location,
  const MacroExpansionFrame *active,
  ParsedExpressions *result
) {
  // Reject body recursion such as `(macro "loop" (args) (expand-macro "loop"))`
  // as well as mutual recursion. Finite nested calls in actual arguments are
  // handled separately by `emit_macro_node()`.
  const MacroExpansionFrame *frame = active;
  uint32_t depth = 0;
  while (frame != NULL) {
    if (frame->macro == definition)
      return parser_fail(parser, "Recursive macro expansion detected");
    frame = frame->previous;
    depth++;
  }
  if (depth >= PARSER_MAX_DEPTH)
    return parser_fail(parser, "Macro expansion depth exceeded");

  // Ordinary calls need no additional argument copies or scope entries.
  bool has_splice = false;
  for (
    const MacroNode *argument = arguments;
    argument != NULL;
    argument = argument->next
  ) {
    if (is_macro_argument_splice(argument)) {
      has_splice = true;
      break;
    }
  }
  if (!has_splice) return expand_macro_bound(
    parser,
    definition,
    arguments,
    caller_bindings,
    NULL,
    call_location,
    active,
    result
  );

  // An operand may capture another macro expansion that replaces this
  // definition. Pin the selected definition until the entire call finishes.
  definition->active_count++;
  bool preserve = parser->definitions->preserve_retired;
  MacroNode *checkpoint = parser->macros->temporary_syntax;
  MacroNode *normalized = NULL;
  MacroNode **tail = &normalized;
  MacroArgumentScope *scopes = NULL;
  MacroArgumentScope **scope_tail = &scopes;
  bool success = false;
  for (
    const MacroNode *argument = arguments;
    argument != NULL;
    argument = argument->next
  ) {
    if (!is_macro_argument_splice(argument)) {
      if (!append_spliced_argument(parser, argument, caller_bindings, false, &tail, &scope_tail))
        goto cleanup;
      continue;
    }
    if (parse_time_kind(parser, caller_bindings, "macro-splice") != SYM_NATIVE_FUNCTION) {
      parser_fail(parser, "Attempt to call a non-function parse-time binding");
      goto cleanup;
    }
    const MacroNode *operand = argument->first_child->next;
    if (operand == NULL || operand->next != NULL) {
      parser_fail(parser, "(macro-splice) expects exactly one argument");
      goto cleanup;
    }
    MacroLiteral sequence = {0};
    const MacroBinding *child_bindings = NULL;
    bool opaque = false;
    bool valid = resolve_argument_splice(
      parser,
      operand,
      caller_bindings,
      0,
      &sequence,
      &child_bindings,
      &opaque
    );
    if (valid) {
      for (
        const MacroNode *child = sequence.node.first_child->next;
        child != NULL;
        child = child->next
      ) {
        if (!append_spliced_argument(parser, child, child_bindings, opaque, &tail, &scope_tail)) {
          valid = false;
          break;
        }
      }
    }
    clean_macro_literal(&parser->interpreter->memory, &sequence);
    if (!valid) goto cleanup;
  }
  success = expand_macro_bound(
    parser,
    definition,
    normalized,
    caller_bindings,
    scopes,
    call_location,
    active,
    result
  );
  goto cleanup;

  cleanup:
    free_macro_nodes(&parser->interpreter->memory, normalized);
    while (scopes != NULL) {
      MacroArgumentScope *next = scopes->next;
      memory_shred(&parser->interpreter->memory, scopes, sizeof(*scopes));
      memory_deallocate(&parser->interpreter->memory, scopes);
      scopes = next;
    }
    release_macro_temporaries(parser, checkpoint, preserve);
    definition->active_count--;
    reclaim_retired_macros(&parser->interpreter->memory, parser->macros);
    return success;
}

static bool expand_macro_call(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  const MacroExpansionFrame *active,
  ParsedExpressions *result
) {
  const MacroNode *name = node->first_child->next;
  MacroLiteral literal = {0};
  bool valid = resolve_directive_string(
    parser,
    name,
    bindings,
    "(expand-macro) requires a parse-time string name",
    "Macro name must be nonempty and contain no null bytes",
    &literal
  );
  MacroDefinition *definition =
    (valid && parse_time_kind(parser, bindings, literal.node.text) == PARSE_TIME_MACRO_KIND)
      ? find_macro(parser->macros, literal.node.text)
      : NULL;
  clean_macro_literal(&parser->interpreter->memory, &literal);
  if (!valid) return false;
  if (definition == NULL)
    return parser_fail(parser, "Macro is not defined before expansion");
  return expand_macro(parser, definition, name->next, bindings, node->location, active, result);
}

// A separate output cursor shares all parse-time state, but collects only
// syntax. No runtime expressions, text allocations or jump caches are touched.
static bool capture_macro_expansion(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  MacroNode **result
) {
  if (parser->capture_depth >= PARSER_MAX_DEPTH)
    return parser_fail(parser, "Maximum macro capture depth exceeded");
  // The actual argument’s original environment determines recursion checks.
  // A finite nested call supplied by the caller is not body recursion.
  const MacroExpansionFrame *active =
    (bindings != NULL && bindings->scope != NULL) ? bindings->scope->frame : NULL;
  MacroNode *children = NULL;
  MacroCapture output = { .tail = &children };
  Parser capture = *parser;
  capture.capture = &output;
  capture.capture_depth++;
  if (active == NULL && node->location.source_id == parser->source_id) {
    capture.position = node->location.byte_offset;
    capture.line = node->location.line;
    capture.column = node->location.column;
  }
  // New definitions created within this invocation cannot have been borrowed
  // by its caller. Protect them only if a later nested capture needs to.
  parser->definitions->preserve_retired = true;
  parser->definitions->protected_generation = parser->definitions->generation;
  *result = NULL;
  ParsedExpressions unused = { .first = EXPR_NONE, .last = EXPR_NONE };
  bool success = false;
  if (!expand_macro_call(&capture, node, bindings, active, &unused)) goto cleanup;

  // A single emitted expression retains its own type. Zero or multiple
  // expressions become a structural sequence, including an empty sequence.
  if (children != NULL && children->next == NULL) {
    *result = children;
    children = NULL;
  } else {
    MacroNode marker = {
      .kind = EXPR_NAME,
      .text = "seq",
      .text_length = sizeof("seq") - 1u, // Exclude the terminating NUL.
      .location = node->location,
    };
    MacroNode sequence = {
      .kind = EXPR_LIST,
      .first_child = &marker,
      .location = node->location,
    };
    if (!clone_macro_syntax(parser, &sequence, NULL, NULL, 0, result)) goto cleanup;
    (*result)->first_child->next = children;
    children = NULL;
  }
  success = true;
  goto cleanup;

  cleanup:
    free_macro_nodes(&parser->interpreter->memory, children);
    if (!success) {
      free_macro_nodes(&parser->interpreter->memory, *result);
      *result = NULL;
    }
    return success;
}

// Capture the authored initializer, not the contents of an inserted AST.
// A copied tree owns its text and survives the invocation and redefinitions.
static bool capture_definition_syntax(
  Parser *parser,
  const MacroNode *source,
  const MacroBinding *bindings,
  uint32_t depth,
  MacroNode **result
) {
  if (depth >= PARSER_MAX_DEPTH)
    return parser_fail(parser, "Maximum definition syntax depth exceeded");
  if (source->captured_argument)
    return clone_macro_syntax(parser, source, NULL, NULL, depth, result);
  if (
    source->kind == EXPR_NAME &&
    bindings != NULL &&
    !bindings->scope_only &&
    !source->literal_name
  ) {
    const MacroBinding *binding = find_visible_macro_binding(parser, bindings, source->text);
    if (binding != NULL && !binding->implicit_argc) {
      return capture_definition_syntax(
        parser,
        binding->value,
        binding->value_bindings,
        depth + 1u,
        result
      );
    }
    if (binding == NULL) {
      const SourceDefinition *definition = find_local_definition(parser, bindings, source->text);
      if (definition != NULL && definition->syntax != NULL)
        return clone_macro_syntax(parser, definition->syntax, NULL, NULL, depth, result);
    }
  }
  if (source->kind == EXPR_LIST) {
    const MacroNode *head = source->first_child;
    if (head != NULL && head->kind == EXPR_NAME) {
      if (
        parse_native_capability(head->text) == PARSE_NATIVE_BOTH &&
        parse_time_kind(parser, bindings, head->text) != SYM_NATIVE_FUNCTION
      ) return parser_fail(parser, "Attempt to call a non-function parse-time binding");
      if (strcmp(head->text, "expand-macro") == 0)
        return capture_macro_expansion(parser, source, bindings, result);
      if (strcmp(head->text, "expand") == 0 || strcmp(head->text, "expand-from") == 0) {
        MacroLiteral key = {0};
        bool success = resolve_expansion_name(
          parser,
          head->next,
          bindings,
          depth,
          strcmp(head->text, "expand-from") == 0,
          &key
        );
        if (success) {
          const MacroBinding *binding = find_visible_macro_binding(parser, bindings, key.node.text);
          if (binding != NULL) {
            success = capture_definition_syntax(
              parser,
              binding->value,
              binding->value_bindings,
              depth + 1u,
              result
            );
          } else {
            MacroLiteral literal = {0};
            success = resolve_macro_literal_impl(
              parser,
              &key.node,
              bindings,
              depth,
              "Expected bound syntax",
              MACRO_LITERAL_CLASSIFY_SYNTAX,
              &literal
            );
            if (success)
              success = clone_macro_syntax(parser, &literal.node, NULL, NULL, depth, result);
            clean_macro_literal(&parser->interpreter->memory, &literal);
          }
        }
        clean_macro_literal(&parser->interpreter->memory, &key);
        return success;
      }
      if (strcmp(head->text, "descend") == 0) {
        MacroLiteral literal = {0};
        bool success = descend_macro_expression(parser, source, bindings, depth, &literal);
        if (success)
          success = clone_macro_syntax(parser, &literal.node, NULL, NULL, depth, result);
        clean_macro_literal(&parser->interpreter->memory, &literal);
        return success;
      }
      if (strcmp(head->text, "expr-flatten-seq") == 0)
        return flatten_expression_sequences(parser, source, bindings, depth, result);
      if (strcmp(head->text, "expr-get") == 0) {
        const MacroNode *child = NULL;
        if (!select_expression_child(parser, source, bindings, depth, &child)) return false;
        MacroNode selected = {0};
        if (!expression_child_syntax(parser, child, &selected)) return false;
        // A definition owns its selected subtree independently of the source.
        // Clone it without reprocessing its contents or capturing local names.
        bool success = clone_macro_syntax(parser, &selected, NULL, NULL, depth, result);
        memory_shred(&parser->interpreter->memory, &selected, sizeof(selected));
        return success;
      }
      if (strcmp(head->text, "macro-get-arg") == 0 && bindings != NULL) {
        const MacroNode *argument = NULL;
        const MacroBinding *caller = NULL;
        if (!select_macro_argument(parser, source, bindings, depth, &argument, &caller))
          return false;
        return capture_definition_syntax(parser, argument, caller, depth + 1u, result);
      }
    }
  }
  // Copy the root independently, then visit only its original children.
  MacroNode root = *source;
  root.first_child = NULL;
  if (!clone_macro_syntax(parser, &root, NULL, NULL, depth, result)) return false;
  MacroNode **tail = &(*result)->first_child;
  for (
    const MacroNode *child = source->first_child;
    child != NULL;
    child = child->next
  ) {
    if (!capture_definition_syntax(parser, child, bindings, depth + 1u, tail)) return false;
    tail = &(*tail)->next;
  }
  return true;
}

// Publish a local definition through the ordinary shared namespace. Register
// the exact key once, before publishing it, so cleanup needs no allocation.
static bool set_local_definition(
  Parser *parser,
  MacroDeferScope *scope,
  const char *name,
  size_t length,
  MacroNode *syntax
) {
  size_t prefix_length = strlen(scope->local_prefix);
  if (length > (SIZE_MAX - sizeof(MacroLocalDefinition) - prefix_length - 1u))
    return parser_fail(parser, "Local definition name exceeds allocation limit");
  size_t key_length = prefix_length + length;
  for (
    MacroLocalDefinition *local = scope->locals;
    local != NULL;
    local = local->next
  ) {
    if (strcmp(local->name + prefix_length, name) == 0)
      return set_parse_time_definition(parser, local->name, key_length, syntax, true);
  }
  // +1 includes the key’s terminating NUL. The registration owns its copy.
  size_t size = sizeof(MacroLocalDefinition) + (key_length + 1u);
  const MemoryState *memory = &parser->interpreter->memory;
  MacroLocalDefinition *local = memory_allocate(memory, size);
  if (local == NULL) return parser_fail(parser, "Unable to allocate local definition key");
  *local = (MacroLocalDefinition) { .next = scope->locals, .size = size };
  memcpy(local->name, scope->local_prefix, prefix_length);
  memcpy(local->name + prefix_length, name, length + 1u);
  if (!set_parse_time_definition(parser, local->name, key_length, syntax, true)) {
    memory_shred(memory, local, size);
    memory_deallocate(memory, local);
    return false;
  }
  scope->locals = local;
  return true;
}

static bool emit_parse_time_definition(
  Parser *parser,
  const MacroNode *head,
  const MacroBinding *bindings,
  const MacroExpansionFrame *active
) {
  bool local_reduced = strcmp(head->text, "local-define-reduced") == 0;
  bool reduced = local_reduced || strcmp(head->text, "define-reduced") == 0;
  bool local = local_reduced || strcmp(head->text, "local-define") == 0;
  bool defined = reduced || local || strcmp(head->text, "define") == 0;
  if (local && (active == NULL || active->defer_scope == NULL)) {
    return parser_fail(
      parser,
      local_reduced
        ? "(local-define-reduced) requires an active macro expansion"
        : "(local-define) requires an active macro expansion"
    );
  }
  const MacroNode *argument = head->next;
  const MacroNode *value = argument != NULL ? argument->next : NULL;
  const char *invalid = "(undefine) expects exactly one parse-time string name";
  if (reduced) {
    invalid =
      local
        ? "(local-define-reduced) expects a parse-time string name and a parse-time value"
        : "(define-reduced) expects a parse-time string name and a parse-time value";
  } else if (defined) {
    invalid =
      local
        ? "(local-define) expects a parse-time string name and an optional parse-time value"
        : "(define) expects a parse-time string name and an optional parse-time value";
  }
  if (
    argument == NULL ||
    (reduced && value == NULL) ||
    (value != NULL && (!defined || value->next != NULL))
  )
    return parser_fail(parser, invalid);

  MacroLiteral name = {0};
  MacroNode *syntax = NULL;
  bool success = false;

  // Compute the key before processing the initializer. The key must be a string;
  // only the reduced variants require the initializer to compute a value.
  if (!resolve_macro_literal(parser, argument, bindings, 0, invalid, &name))
    goto cleanup;
  if (name.node.kind != EXPR_STRING || name.node.text == NULL) {
    parser_fail(parser, invalid);
    goto cleanup;
  }

  if (name.node.text_length == 0 || strlen(name.node.text) != name.node.text_length) {
    parser_fail(parser, "Parse-time flag name must be nonempty and contain no null bytes");
    goto cleanup;
  }
  if (!defined) {
    const SourceDefinition *visible = find_local_definition(parser, bindings, name.node.text);
    const char *key = visible != NULL ? visible->name : name.node.text;
    success = set_parse_time_definition(parser, key, strlen(key), NULL, false);
    goto cleanup;
  }
  // Apply the ordinary source-name restrictions to new short names, not to
  // the generated prefix. Existing namespace keys may still be shadowed.
  if (
    local &&
    parse_time_kind(parser, bindings, name.node.text) == SYM_EMPTY &&
    find_source_definition(parser, name.node.text) == NULL &&
    parse_native_capability(name.node.text) == PARSE_NATIVE_NONE
  ) {
    if (name.node.text[0] == '-') {
      parser_fail(parser, "Parse-time flag name cannot start with a dash");
      goto cleanup;
    }
    if (strchr(name.node.text, '=') != NULL) {
      parser_fail(parser, "Parse-time definition name cannot contain “=”");
      goto cleanup;
    }
  }
  // The short form stores exactly the same AST as an explicit literal `1`.
  MacroNode flag = {
    .kind = EXPR_U32,
    .data = 1u,
    .text = "1",
    .text_length = 1u,
    .location = head->location,
  };
  if (reduced) {
    // Reduce once in the current environment, just like an explicit descend.
    // Clone before publishing the replacement: the result may borrow its text
    // from the previous definition, and literal name values must stay literal.
    MacroLiteral literal = {0};
    bool captured = resolve_condition_operand(
      parser,
      value,
      bindings,
      1u, // Match the depth of an initializer inside an explicit descend wrapper.
      &literal
    );
    if (captured) {
      literal.node.location = value->location;
      captured = clone_macro_syntax(parser, &literal.node, NULL, NULL, 0, &syntax);
    }
    clean_macro_literal(&parser->interpreter->memory, &literal);
    if (!captured) goto cleanup;
  } else if (!capture_definition_syntax(
    parser,
    value != NULL ? value : &flag,
    bindings,
    0,
    &syntax
  )) goto cleanup;
  if (local) {
    success = set_local_definition(
      parser,
      active->defer_scope,
      name.node.text,
      name.node.text_length,
      syntax
    );
  } else {
    success = set_parse_time_definition(
      parser,
      name.node.text,
      name.node.text_length,
      syntax,
      false
    );
  }
  if (success) syntax = NULL; // Ownership transferred to the definition.
  goto cleanup;

  cleanup:
    free_macro_nodes(&parser->interpreter->memory, syntax);
    clean_macro_literal(&parser->interpreter->memory, &name);
    return success;
}

// Capture the caller’s authored syntax before emission. Do not dispatch parser
// operations in the inserted fragment or capture names from the receiving macro.
static bool emit_macro_argument(
  Parser *parser,
  const MacroNode *argument,
  const MacroBinding *bindings,
  const MacroExpansionFrame *active,
  ParsedExpressions *result
) {
  MacroNode *syntax = NULL;
  bool success = capture_definition_syntax(parser, argument, bindings, 0, &syntax);
  if (success) success = emit_stored_syntax(parser, syntax, active, result);
  free_macro_nodes(&parser->interpreter->memory, syntax);
  return success;
}

// Associate provenance only after a final expression has been allocated.
// An existing macro invocation may emit enough nodes to grow the expression
// table without registering another invocation, so reserve again as needed.
static bool record_macro_expression_trace(
  Parser *parser,
  uint32_t index,
  const MacroExpansionTrace *trace
) {
  SourceRegistry *registry = parser->includes->registry;
  if (
    index >= registry->expression_macro_trace_capacity &&
    !reserve_expression_macro_traces(registry, parser->interpreter->storage.expression_capacity)
  ) return parser_fail(parser, "Unable to grow macro expression trace storage");
  if (!set_expression_macro_trace(registry, index, trace))
    return parser_fail(parser, "Unable to record macro expression trace");
  return true;
}

// Expand a single temporary AST node into zero or more runtime expressions.
// For `(+ x x)` with `x` bound to `(* 2 3)`, emit `(+ (* 2 3) (* 2 3))`.
// Special parse-time forms are processed here instead of becoming runtime nodes.
static bool emit_bound_syntax(
  Parser *parser,
  const MacroNode *name,
  const MacroBinding *bindings,
  const MacroExpansionFrame *active,
  ParsedExpressions *result
) {
  const MacroBinding *binding = find_visible_macro_binding(parser, bindings, name->text);
  if (binding != NULL)
    return emit_macro_argument(parser, binding->value, binding->value_bindings, active, result);
  MacroLiteral literal = {0};
  bool success = resolve_macro_literal_impl(
    parser,
    name,
    bindings,
    0,
    "Expected bound syntax",
    MACRO_LITERAL_CLASSIFY_SYNTAX,
    &literal
  );
  if (success) success = emit_stored_syntax(parser, &literal.node, active, result);
  clean_macro_literal(&parser->interpreter->memory, &literal);
  return success;
}

static bool emit_macro_node_impl(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  const MacroExpansionFrame *active,
  ParsedExpressions *result,
  bool opaque
) {
  *result = (ParsedExpressions) { .first = EXPR_NONE, .last = EXPR_NONE };
  if (node->captured_argument) {
    opaque = true;
    bindings = NULL;
  }
  // Raw direct branches retain their own source sites. Generated syntax uses
  // the expansion call site instead, preserving the existing macro trace.
  if (active == NULL && node->location.source_id == parser->source_id) {
    parser->position = node->location.byte_offset;
    parser->line = node->location.line;
    parser->column = node->location.column;
  }
  // Confetti normalizes conditional bodies before knowing which will be
  // selected. A deferred diagnostic is only an error when actually emitted.
  if (node->kind == MACRO_NODE_SYNTAX_ERROR)
    return parser_fail(parser, node->text);

  // Confetti assignment/indexing sugar implicitly quotes a bare target name.
  // In `macro "put" args x {x = 42}`, expanding with `number` must emit
  // `(set "number" 42)`, not `(set "x" 42)`. Resolve names through their
  // original binding environments, but never evaluate or accept strings/lists.
  // The wrapper survives cloning generated macro definitions as well.
  if (node->kind == MACRO_NODE_QUOTED_NAME) {
    const MacroNode *name = NULL;
    if (!resolve_macro_argument_syntax(
      parser,
      node->first_child,
      bindings,
      0, // Start a new raw argument lookup.
      false, // Implicit substitution is limited to invocation-local bindings.
      &name
    )) return false;
    if (name == NULL || name->kind != EXPR_NAME || name->text == NULL)
      return parser_fail(parser, "Assignment or indexed target expects a bare symbol name");
    MacroNode quoted = *name;
    quoted.kind = EXPR_STRING;
    return emit_macro_node(parser, &quoted, NULL, active, result);
  }

  // Only unquoted name nodes can be local references: `x` can be replaced
  // by a complete AST, while `"x"` remains a literal string. Function-name
  // positions are treated just like other name nodes. Global definitions
  // require explicit expansion and never supply an implicit replacement.
  if (!opaque && node->kind == EXPR_NAME && !node->literal_name) {
    const MacroBinding *binding = find_visible_macro_binding(parser, bindings, node->text);
    if (binding != NULL && !binding->implicit_argc) {
      return emit_macro_argument(
        parser,
        binding->value,
        binding->value_bindings,
        active,
        result
      );
    }
    if (
      bindings != NULL &&
      !bindings->scope_only &&
      binding == NULL &&
      find_local_definition(parser, bindings, node->text) != NULL
    )
      return emit_bound_syntax(parser, node, bindings, active, result);
  }

  // A stored sequence splices its children without dispatching their heads.
  if (opaque && macro_expression_is_sequence(node)) {
    if (parser->depth >= (PARSER_MAX_DEPTH - parser->splice_depth))
      return parser_fail(parser, "Maximum nesting depth exceeded");
    parser->splice_depth++;
    bool success = true;
    for (const MacroNode *child = node->first_child->next; child != NULL; child = child->next) {
      ParsedExpressions added = { .first = EXPR_NONE, .last = EXPR_NONE };
      if (!emit_stored_syntax(parser, child, active, &added)) {
        success = false;
        break;
      }
      append_expressions(parser->interpreter, result, added);
    }
    parser->splice_depth--;
    return success;
  }

  const MacroNode *resolved_list_head = NULL;
  if (!opaque && node->kind == EXPR_LIST) {
    const MacroNode *head = node->first_child;
    // A substituted function-name position can also designate a parser operation.
    const MacroNode *resolved_head = NULL;
    if (!resolve_macro_argument_syntax(
      parser,
      head,
      bindings,
      0, // Start a new raw argument lookup.
      false, // Implicit substitution is limited to invocation-local bindings.
      &resolved_head
    )) return false;

    // A computed name may have required a captured macro expansion. Reuse
    // it when emitting an ordinary call instead of invoking it a second time.
    if (resolved_head != NULL && resolved_head != head && resolved_head->kind == EXPR_NAME)
      resolved_list_head = resolved_head;

    // Structural functions are not runtime calls, even if a visible binding
    // overrides one. Ordinary runtime functions remain in their own namespace.
    bool literal_seq = (
      resolved_head != NULL &&
      resolved_head->kind == EXPR_NAME &&
      resolved_head->literal_name &&
      strcmp(resolved_head->text, "seq") == 0
    );
    if (!literal_seq && head != NULL && head->kind == EXPR_NAME) {
      ParseNativeCapability capability = parse_native_capability(head->text);
      if (
        (capability == PARSE_NATIVE_STRUCTURAL || capability == PARSE_NATIVE_BOTH) &&
        parse_time_kind(parser, bindings, head->text) != SYM_NATIVE_FUNCTION
      ) return parser_fail(parser, "Attempt to call a non-function parse-time binding");
    }
    if (!literal_seq && resolved_head != NULL && resolved_head->kind == EXPR_NAME) {
      ParseNativeCapability capability = parse_native_capability(resolved_head->text);
      if (
        (capability == PARSE_NATIVE_STRUCTURAL || capability == PARSE_NATIVE_BOTH) &&
        parse_time_kind(parser, bindings, resolved_head->text) != SYM_NATIVE_FUNCTION
      ) return parser_fail(parser, "Attempt to call a non-function parse-time binding");
    }

    if (
      resolved_head != NULL &&
      resolved_head->kind == EXPR_NAME &&
      strcmp(resolved_head->text, "expr-get") == 0
    ) {
      const MacroNode *child = NULL;
      if (!select_expression_child(
        parser,
        node,
        bindings,
        0, // Direct substitution starts at the root of parse-time evaluation.
        &child
      )) return false;
      MacroNode selected = {0};
      if (!expression_child_syntax(parser, child, &selected)) return false;
      parser->has_source_expressions = true;
      bool success = emit_stored_syntax(parser, &selected, active, result);
      memory_shred(&parser->interpreter->memory, &selected, sizeof(selected));
      return success;
    }

    if (
      resolved_head != NULL &&
      resolved_head->kind == EXPR_NAME &&
      strcmp(resolved_head->text, "expr-flatten-seq") == 0
    ) {
      MacroNode *syntax = NULL;
      if (!flatten_expression_sequences(parser, node, bindings, 0, &syntax)) return false;
      parser->has_source_expressions = true;
      bool success = emit_stored_syntax(parser, syntax, active, result);
      free_macro_nodes(&parser->interpreter->memory, syntax);
      return success;
    }

    if (
      resolved_head != NULL &&
      resolved_head->kind == EXPR_NAME &&
      strcmp(resolved_head->text, "macro-emit") == 0
    ) {
      if (active == NULL || active->defer_scope == NULL)
        return parser_fail(parser, "(macro-emit) requires an active macro expansion");
      const MacroNode *operand = head->next;
      if (operand == NULL || operand->next != NULL)
        return parser_fail(parser, "(macro-emit) expects exactly one argument");
      if (parser->capture == NULL)
        return emit_macro_argument(parser, operand, bindings, active, result);

      // Append one owned tree before the ordinary emitter can splice its
      // sequences. The capture also owns any partial tree on failure.
      MacroNode **tail = parser->capture->tail;
      if (!capture_definition_syntax(parser, operand, bindings, 0, tail)) return false;
      parser->capture->tail = &(*tail)->next;
      parser->has_source_expressions = true;
      return true;
    }

    if (
      resolved_head != NULL &&
      resolved_head->kind == EXPR_NAME &&
      strcmp(resolved_head->text, "macro-splice") == 0
    ) return parser_fail(parser, "(macro-splice) requires a direct (expand-macro) argument");

    // Indexed argument substitution, like a formal name, emits raw syntax.
    // Do not evaluate a selected runtime call merely to substitute it.
    if (
      resolved_head != NULL &&
      resolved_head->kind == EXPR_NAME &&
      strcmp(resolved_head->text, "macro-get-arg") == 0
    ) {
      const MacroNode *argument = NULL;
      const MacroBinding *argument_bindings = NULL;
      if (!select_macro_argument(
        parser,
        node,
        bindings,
        0, // Direct substitution starts at the root of parse-time evaluation.
        &argument,
        &argument_bindings
      )) return false;
      return emit_macro_argument(parser, argument, argument_bindings, active, result);
    }

    // A template such as `(seq x y)` emits the substituted children in order,
    // without allocating a list node or introducing a runtime scope. The same
    // applies when a formal function name is bound to the bare name `seq`.
    if (
      resolved_head != NULL &&
      resolved_head->kind == EXPR_NAME &&
      !resolved_head->literal_name &&
      strcmp(resolved_head->text, "seq") == 0
    ) return emit_macro_splice(parser, head->next, bindings, active, result);

    if (
      resolved_head != NULL &&
      resolved_head->kind == EXPR_NAME &&
      strcmp(resolved_head->text, "macro-if") == 0
    ) return emit_macro_if(parser, head->next, bindings, active, result);

    if (
      resolved_head != NULL &&
      resolved_head->kind == EXPR_NAME &&
      (
        strcmp(resolved_head->text, "macro-repeat") == 0 ||
        strcmp(resolved_head->text, "macro-while") == 0
      )
    ) return emit_macro_loop(
      parser,
      head->next,
      bindings,
      active,
      strcmp(resolved_head->text, "macro-repeat") == 0,
      result
    );

    if (
      resolved_head != NULL &&
      resolved_head->kind == EXPR_NAME &&
      strcmp(resolved_head->text, "macro-defer") == 0
    ) return register_macro_defer(parser, head->next, bindings, active);

    if (
      resolved_head != NULL &&
      resolved_head->kind == EXPR_NAME &&
      (
        strcmp(resolved_head->text, "error") == 0 ||
        strcmp(resolved_head->text, "error-poly") == 0 ||
        strcmp(resolved_head->text, "macro-assert") == 0
      )
    ) return emit_macro_diagnostic(
      parser,
      head->next,
      bindings,
      strcmp(resolved_head->text, "macro-assert") == 0,
      strcmp(resolved_head->text, "error-poly") == 0
    );

    if (
      resolved_head != NULL &&
      resolved_head->kind == EXPR_NAME &&
      (
        strcmp(resolved_head->text, "expand") == 0 ||
        strcmp(resolved_head->text, "expand-from") == 0
      )
    ) {
      MacroLiteral key = {0};
      bool success = resolve_expansion_name(
        parser,
        head->next,
        bindings,
        0,
        strcmp(resolved_head->text, "expand-from") == 0,
        &key
      );
      if (success) {
        parser->has_source_expressions = true;
        success = emit_bound_syntax(parser, &key.node, bindings, active, result);
      }
      clean_macro_literal(&parser->interpreter->memory, &key);
      return success;
    }

    if (
      resolved_head != NULL &&
      resolved_head->kind == EXPR_NAME &&
      strcmp(resolved_head->text, "descend") == 0
    ) {
      parser->has_source_expressions = true;
      MacroLiteral literal = {0};
      bool success = resolve_macro_literal(
        parser,
        node,
        bindings,
        0,
        "Expected a literal",
        &literal
      );
      if (success) success = emit_macro_node(parser, &literal.node, NULL, active, result);
      clean_macro_literal(&parser->interpreter->memory, &literal);
      return success;
    }

    // Expand a nested call stored in the body, e.g. `(expand-macro "inner" x)`.
    // Resolve the name, then normalize explicit splices. Ordinary actual
    // arguments remain raw syntax until substitution.
    if (
      head != NULL &&
      head->kind == EXPR_NAME &&
      strcmp(head->text, "expand-macro") == 0
    ) {
      parser->has_source_expressions = true;
      return expand_macro_call(parser, node, bindings, active, result);
    }
    // `(instruction "custom" x)` and `(macro "inner" (args) 42)` have
    // parse-time effects, but their wrappers contribute no runtime expressions.
    if (head != NULL && head->kind == EXPR_NAME && strcmp(head->text, "instruction") == 0) {
      return emit_macro_instruction(parser, node, bindings);
    }
    if (head != NULL && head->kind == EXPR_NAME && strcmp(head->text, "macro") == 0) {
      return emit_macro_definition(parser, node, bindings);
    }
    // Ordinary definitions remain global; local declarations belong to the invocation.
    if (
      head != NULL &&
      head->kind == EXPR_NAME &&
      (
        strcmp(head->text, "define") == 0 ||
        strcmp(head->text, "local-define") == 0 ||
        strcmp(head->text, "define-reduced") == 0 ||
        strcmp(head->text, "local-define-reduced") == 0 ||
        strcmp(head->text, "undefine") == 0
      )
    ) return emit_parse_time_definition(parser, head, bindings, active);
    // Process a generated include such as `(include "other.lisp")` when
    // include-aware parsing is enabled. Resolve its path in the caller’s context.
    if (
      head != NULL &&
      head->kind == EXPR_NAME &&
      strcmp(head->text, "include") == 0 &&
      parser->includes != NULL
    ) {
      parser->has_source_expressions = true;
      const MacroNode *path = head->next;
      if (path == NULL || path->next != NULL)
        return parser_fail(parser, "(include) expects exactly one string path expression");
      MacroLiteral literal = {0};
      bool success = resolve_directive_string(
        parser,
        path,
        bindings,
        "(include) expects a parse-time string path",
        "(include) path must be nonempty and contain no null bytes",
        &literal
      );
      if (success) {
        // Attribute relative includes to the expansion site, not the template.
        ExpressionSourceLocation site = macro_source_location(parser);
        Parser included_parser = *parser;
        included_parser.active_macro = active;
        success = parse_include_file(
          &included_parser,
          literal.node.text,
          site.byte_offset,
          site.line,
          site.column,
          result
        );
      }
      clean_macro_literal(&parser->interpreter->memory, &literal);
      return success;
    }
    // Select a generated parse-time branch, e.g. `(when-defined "DEBUG" x)`.
    // Resolve the flag name; only the selected body is emitted, with
    // the current bindings and no additional list or runtime scope.
    if (
      head != NULL &&
      head->kind == EXPR_NAME &&
      (
        strcmp(head->text, "when-defined") == 0 ||
        strcmp(head->text, "when-not-defined") == 0
      )
    ) {
      const MacroNode *name = head->next;
      MacroLiteral literal = {0};
      bool valid = resolve_directive_string(
        parser,
        name,
        bindings,
        "Parse-time condition expects a parse-time string flag name",
        "Parse-time flag name must be nonempty and contain no null bytes",
        &literal
      );
      bool wanted = strcmp(head->text, "when-defined") == 0;
      bool selected = valid && (
        (parse_time_kind(parser, bindings, literal.node.text) != SYM_EMPTY) == wanted
      );
      clean_macro_literal(&parser->interpreter->memory, &literal);
      if (!valid) return false;
      if (!selected) return true;
      return emit_macro_splice(parser, name->next, bindings, active, result);
    }
  }

  // Expanded list depth is bounded just like directly parsed source lists.
  // Transparent wrappers use `splice_depth` instead of the ordinary list depth.
  uint32_t kind = node->kind == MACRO_NODE_RAW_LIST ? EXPR_LIST : node->kind;
  if (
    kind == EXPR_LIST &&
    parser->depth >= (PARSER_MAX_DEPTH - parser->splice_depth)
  )
    return parser_fail(parser, "Maximum nesting depth exceeded");

  if (parser->capture != NULL) {
    // Clone only the root; process its authored children through the same
    // emitter so splices and deferred parse-time effects behave identically.
    MacroNode root = *node;
    root.first_child = NULL;
    MacroNode *copy = NULL;
    bool success = clone_macro_syntax(parser, &root, NULL, NULL, 0, &copy);
    if (copy != NULL) {
      *parser->capture->tail = copy;
      parser->capture->tail = &copy->next;
    }
    if (!success) return false;
    parser->has_source_expressions = true;
    if (kind != EXPR_LIST) return true;

    MacroNode **outer_tail = parser->capture->tail;
    parser->capture->tail = &copy->first_child;
    parser->depth++;
    for (const MacroNode *child = node->first_child; child != NULL; child = child->next) {
      ParsedExpressions unused = { .first = EXPR_NONE, .last = EXPR_NONE };
      bool selected_head = child == node->first_child && resolved_list_head != NULL;
      if (!emit_macro_node_impl(
        parser,
        selected_head ? resolved_list_head : child,
        selected_head ? NULL : bindings,
        active,
        &unused,
        opaque || selected_head
      )) {
        success = false;
        break;
      }
    }
    parser->depth--;
    parser->capture->tail = outer_tail;
    return success;
  }

  // Ordinary syntax becomes an interpreter expression here. Numeric data is
  // copied directly; names and strings receive their own runtime text storage.
  parser->has_source_expressions = true;
  uint32_t index = EXPR_NONE;
  if (!new_expression(parser, kind, &index)) return false;
  parser->interpreter->storage.expressions[index].data = node->data;
  if (node->kind == EXPR_STRING || node->kind == EXPR_NAME) {
    uint32_t allocation;
    if (!allocate_text(parser, node->text, node->text_length, &allocation)) return false;
    parser->interpreter->storage.expressions[index].data = allocation;
  }
  // Preserve the template node’s location (or the supplied argument’s location)
  // and associate the runtime expression with the active expansion trace.
  if (parser->interpreter->storage.expression_source_locations != NULL) {
    parser->interpreter->storage.expression_source_locations[index] = node->location;
    if (
      active != NULL &&
      active->trace != NULL &&
      parser->includes != NULL &&
      parser->includes->registry != NULL
    ) {
      if (!record_macro_expression_trace(parser, index, active->trace)) return false;
    }
  }
  *result = (ParsedExpressions) { .first = index, .last = index };

  // Emit children of an ordinary list such as `(+ x x)`. Each child may expand
  // to multiple siblings, so append ranges rather than assuming one output node.
  if (kind == EXPR_LIST) {
    parser->depth++;
    ParsedExpressions children = { .first = EXPR_NONE, .last = EXPR_NONE };
    const MacroNode *child = node->first_child;
    while (child != NULL) {
      ParsedExpressions added = { .first = EXPR_NONE, .last = EXPR_NONE };
      bool selected_head = child == node->first_child && resolved_list_head != NULL;
      if (!emit_macro_node_impl(
        parser,
        selected_head ? resolved_list_head : child,
        selected_head ? NULL : bindings,
        active,
        &added,
        opaque || selected_head
      )) {
        parser->depth--;
        return false;
      }
      append_expressions(parser->interpreter, &children, added);
      child = child->next;
    }
    parser->depth--;
    // Recursive emission may have relocated the expression table.
    parser->interpreter->storage.expressions[index].first_child = children.first;
  }
  return true;
}

static bool emit_macro_node(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  const MacroExpansionFrame *active,
  ParsedExpressions *result
) {
  bool preserve = parser->definitions->preserve_retired;
  MacroNode *checkpoint = parser->macros->temporary_syntax;
  bool success = emit_macro_node_impl(parser, node, bindings, active, result, false);
  release_macro_temporaries(parser, checkpoint, preserve);
  return success;
}
