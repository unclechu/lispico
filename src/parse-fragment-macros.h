// Parse-time AST macros. This file is intentionally included by parse.c: it
// shares the parser’s lexical primitives but owns no evaluator state.

// Example of the two stages of expansion:
//   (macro "twice" (args "x") (+ x x))
//   (expand-macro "twice" (+ 1 2))
// First parse the template and actual argument into temporary `MacroNode` trees.
// Then bind `x` to `(+ 1 2)` and emit `(+ (+ 1 2) (+ 1 2))` into interpreter
// storage. Only the emitted expressions are evaluated, not the macro machinery.

#include "parse-fragment-definitions.h"

#include <string.h>
#include <inttypes.h>

// A hack to deal with the warnings for `static` signatures without definition.
#ifdef PARSE_IMPLEMENTATION
#  define PARSE_PRIVATE static
#else
#  define PARSE_PRIVATE extern
#endif

PARSE_PRIVATE bool parser_fail(Parser *parser, const char *message);
PARSE_PRIVATE bool skip_layout(Parser *parser);
PARSE_PRIVATE char current_char(const Parser *parser);
PARSE_PRIVATE void advance(Parser *parser);
PARSE_PRIVATE bool parse_string_text(Parser *parser, char (*text)[EXPR_TEXT_SIZE], size_t *length);
PARSE_PRIVATE bool is_atom_delimiter(const Parser *parser);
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

// Free a sibling chain and every child subtree, including partially parsed nodes.
// For `(+ x x)`, this frees the list node, its three children and their text.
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

// Free the formal names stored for a declaration such as `(args "a" "b")`.
static void free_macro_parameters(MacroParameter *parameter) {
  while (parameter != NULL) {
    MacroParameter *next = parameter->next;
    if (parameter->name != NULL) {
      wipe_memory(parameter->name, strlen(parameter->name) + 1u); // +1 for `\0`
      free(parameter->name);
    }
    wipe_memory(parameter, sizeof(*parameter));
    free(parameter);
    parameter = next;
  }
}

// Release all stored `(macro …)` definitions after the parse. Emitted runtime
// expressions have their own storage and do not depend on these templates.
static void free_macro_context(MacroContext *context) {
  MacroDefinition *definition = context->first;
  while (definition != NULL) {
    MacroDefinition *next = definition->next;
    free_macro_nodes(definition->body);
    free_macro_parameters(definition->parameters);
    if (definition->name != NULL) {
      wipe_memory(definition->name, strlen(definition->name) + 1u); // +1 for `\0`
      free(definition->name);
    }
    wipe_memory(definition, sizeof(*definition));
    free(definition);
    definition = next;
  }
  *context = (MacroContext) {0};
}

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
  char *copy = malloc(length + 1u); // +1 for `\0`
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

// Parse a raw syntax tree, not an expression-table node. Parse-time operations
// inside the syntax are deferred until the macro is actually expanded.
// Parse one complete expression, e.g. `(+ x 1)`, `x`, `"hello"` or `42`.
// Used for both macro body expressions and actual arguments of `(expand-macro …)`.
// The caller owns `*result` even if parsing fails after allocating a node.
static bool parse_macro_node(Parser *parser, MacroNode **result) {
  if (!skip_layout(parser)) return false;
  if (parser->position >= parser->length || current_char(parser) == ')')
    return parser_fail(parser, "Expected a macro expression");

  MacroNode *node = malloc(sizeof(*node));
  if (node == NULL) return parser_fail(parser, "Unable to allocate macro expression");
  *node = (MacroNode) { .location = macro_source_location(parser) };
  *result = node; // The owner retains partial nodes for cleanup on failure.

  // Parse a list like `(+ x 1)`: store `+`, `x` and `1` as three sibling
  // children. Nested lists are recursively parsed as single child nodes.
  if (current_char(parser) == '(') {
    if (parser->depth >= PARSER_MAX_DEPTH)
      return parser_fail(parser, "Maximum nesting depth exceeded");
    node->kind = EXPR_LIST;
    advance(parser);
    parser->depth++;
    MacroNode *tail = NULL;
    for (;;) {
      if (!skip_layout(parser)) return false;
      if (parser->position >= parser->length)
        return parser_fail(parser, "Unterminated macro expression list");
      if (current_char(parser) == ')') {
        advance(parser);
        parser->depth--;
        return true;
      }
      // Parse the next complete child, e.g. `(* x 2)` in `(+ (* x 2) 1)`.
      // On failure keep the partially allocated child reachable for cleanup.
      MacroNode *child = NULL;
      if (!parse_macro_node(parser, &child)) {
        if (child != NULL) {
          if (tail == NULL) node->first_child = child;
          else tail->next = child;
        }
        return false;
      }
      if (tail == NULL) node->first_child = child;
      else tail->next = child;
      tail = child;
    }
  }

  // Parse a string literal, e.g. `"x"`. Its decoded contents are stored
  // as EXPR_STRING and never substituted as a parameter reference.
  char text[EXPR_TEXT_SIZE] = {'\0'};
  size_t length = 0;
  if (current_char(parser) == '"') {
    if (!parse_string_text(parser, &text, &length)) return false;
    node->kind = EXPR_STRING;
    node->text_length = length;
    return copy_macro_text(parser, text, length, &node->text);
  }

  // Read an unquoted atom such as `x`, `+`, `42`, `-7` or `1.5`.
  while (!is_atom_delimiter(parser)) {
    if (length >= sizeof(text) - 1u) // -1 to exclude `\0`
      return parser_fail(parser, "Macro atom is too long");
    text[length] = current_char(parser);
    length++;
    advance(parser);
  }
  if (length == 0) return parser_fail(parser, "Expected a macro atom");
  text[length] = '\0';
  String atom = {
    .data = text,
    .base = text,
    .length = length,
    .nul_terminated = true,
  };
  // Convert numeric atoms to the same typed payload used by ordinary expressions.
  // For example, `42` becomes EXPR_U32; signed and floating-point values retain
  // their bit representations in `data`.
  if (is_number_start(atom)) {
    Value number = {0};
    if (parse_number_text(atom, TYPE_VOID, &number) != NUMBER_PARSE_OK)
      return parser_fail(parser, "Invalid macro numeric literal");
    if (number.type == TYPE_U32) {
      node->kind = EXPR_U32;
      node->data = number.as.u32;
    } else if (number.type == TYPE_I32) {
      node->kind = EXPR_I32;
      memcpy(&node->data, &number.as.i32, sizeof(node->data));
    } else if (number.type == TYPE_F32) {
      node->kind = EXPR_F32;
      memcpy(&node->data, &number.as.f32, sizeof(node->data));
    } else {
      return parser_fail(parser, "Unsupported macro numeric literal");
    }
    return true;
  }
  // Non-numeric atoms become EXPR_NAME nodes, e.g. `x` or `+`.
  // Whether `x` is a parameter reference is decided later, during expansion.
  if (length >= SYMBOL_NAME_SIZE)
    return parser_fail(parser, "Macro name exceeds SYMBOL_NAME_SIZE");
  node->kind = EXPR_NAME;
  node->text_length = length;
  return copy_macro_text(parser, text, length, &node->text);
}

// Look up the literal name `foo` from `(expand-macro "foo" …)` in the
// parse-local registry. Ordinary runtime names are not looked up here.
static const MacroDefinition* find_macro(
  const MacroContext *context,
  const char *name
) {
  const MacroDefinition *macro = context->first;
  while (macro != NULL) {
    if (strcmp(macro->name, name) == 0) return macro;
    macro = macro->next;
  }
  return NULL;
}

// Parse `"foo"` in `(macro "foo" …)` or `(expand-macro "foo" …)`,
// or a quoted formal name such as `"a"` in `(args "a" "b")`.
// Return the decoded name without quotes; reject empty names and embedded NULs.
static bool parse_macro_name(Parser *parser, char **name) {
  if (current_char(parser) != '"')
    return parser_fail(parser, "Macro name must be a literal string");
  char text[EXPR_TEXT_SIZE] = {'\0'};
  size_t length = 0;
  if (!parse_string_text(parser, &text, &length)) return false;
  if (length == 0 || strlen(text) != length)
    return parser_fail(parser, "Macro name must be nonempty and contain no null bytes");
  return copy_macro_text(parser, text, length, name);
}

// Parse macro definition like `(macro "foo" (args "a" "b" "c") expr…)`.
// The definition is registered for later expansions, but emits no runtime
// expression. A body can be empty, and `(args)` is required even with no parameters.
static bool parse_macro_definition(Parser *parser, ParsedExpressions *result) {
  ExpressionSourceLocation location = macro_source_location(parser);
  advance(parser); // `(`
  if (!skip_layout(parser)) return false;

  const char keyword[] = "macro";
  // -1 to exclude `\0` coming from the C string literal.
  for (size_t i = 0; i < sizeof(keyword) - 1u; ++i) advance(parser);
  if (!skip_layout(parser)) return false;

  MacroDefinition *definition = malloc(sizeof(*definition));
  if (definition == NULL) return parser_fail(parser, "Unable to allocate macro definition");
  *definition = (MacroDefinition) { .location = location };
  // Link immediately so failure cleanup also handles incomplete definitions.
  if (parser->macros->last == NULL) parser->macros->first = definition;
  else parser->macros->last->next = definition;
  parser->macros->last = definition;

  // Parse the literal name `"foo"` from `(macro "foo" (args …) …)`.
  if (!parse_macro_name(parser, &definition->name)) return false;
  if (find_macro(parser->macros, definition->name) != definition)
    return parser_fail(parser, "Macro is already defined");

  if (!skip_layout(parser)) return false;

  if (current_char(parser) != '(')
    return parser_fail(parser, "(macro) requires an (args …) declaration");
  advance(parser); // `(` of expected opening `(args)`
  if (!skip_layout(parser)) return false;

  // Confirm the `args` keyword in `(args "a" "b" "c")`.
  const char args_keyword[] = "args";
  // -1 to exclude `\0` coming from the C string literal.
  for (size_t i = 0; i < sizeof(args_keyword) - 1u; ++i) {
    if (current_char(parser) != args_keyword[i])
      return parser_fail(parser, "(macro) requires an (args …) declaration");
    advance(parser);
  }

  if (!is_atom_delimiter(parser))
    return parser_fail(parser, "(macro) requires an (args …) declaration");

  // Parse each argument definition of `(args)` declaration.
  // Parse `a`, `b`, `c` from `(args "a" "b" "c")`.
  MacroParameter *tail = NULL;
  for (;;) {
    if (!skip_layout(parser)) return false;
    if (parser->position >= parser->length)
      return parser_fail(parser, "Unterminated macro argument declaration");
    if (current_char(parser) == ')') {
      advance(parser);
      break;
    }
    // Create one formal parameter and link it before parsing its name, so
    // `free_macro_context()` can also release it if the name is invalid.
    MacroParameter *parameter = malloc(sizeof(*parameter));
    if (parameter == NULL)
      return parser_fail(parser, "Unable to allocate macro parameter");
    *parameter = (MacroParameter) {0};
    if (tail == NULL) definition->parameters = parameter;
    else tail->next = parameter;
    tail = parameter;
    if (!parse_macro_name(parser, &parameter->name)) return false;
    if (strlen(parameter->name) >= SYMBOL_NAME_SIZE)
      return parser_fail(parser, "Macro parameter name exceeds SYMBOL_NAME_SIZE");
    for (
      MacroParameter *existing = definition->parameters;
      existing != parameter;
      existing = existing->next
    ) {
      if (strcmp(existing->name, parameter->name) == 0)
        return parser_fail(parser, "Duplicate macro parameter");
    }
    definition->parameter_count++;
  }

  // Parse all expressions after `(args …)` up to the definition’s closing `)`.
  // In `(macro "foo" (args "a") (* a 2) (+ a 5))`, the body is the sibling
  // chain `(* a 2)` -> `(+ a 5)`, without an implicit `(do …)` wrapper.
  // Any parse-time forms inside those expressions remain syntax until expansion.
  MacroNode *body_tail = NULL;
  for (;;) {
    if (!skip_layout(parser)) return false;
    if (parser->position >= parser->length)
      return parser_fail(parser, "Unterminated (macro) definition");
    if (current_char(parser) == ')') {
      advance(parser);
      *result = (ParsedExpressions) { .first = EXPR_NONE, .last = EXPR_NONE };
      return true;
    }
    MacroNode *node = NULL;
    if (!parse_macro_node(parser, &node)) {
      if (node != NULL) {
        if (body_tail == NULL) definition->body = node;
        else body_tail->next = node;
      }
      return false;
    }
    if (body_tail == NULL) definition->body = node;
    else body_tail->next = node;
    body_tail = node;
  }
}

// Find the actual argument for an unquoted formal name. For bindings
// `a` -> `20` and `b` -> `(+ 1 2)`, looking up `b` returns the list AST.
static const MacroBinding* find_macro_binding(
  const MacroBinding *bindings,
  const char *name
) {
  const MacroBinding *binding = bindings;
  while (binding != NULL) {
    if (strcmp(binding->name, name) == 0) return binding;
    binding = binding->next;
  }
  return NULL;
}

// Resolve a substituted argument only for an instruction’s restricted
// literal grammar. No ordinary expressions are evaluated at parse time.
// E.g. `(instruction "custom" n)` with `n` bound to `123` resolves to the
// numeric node `123`. If `n` refers to an outer parameter, follow that binding
// too. A list like `(+ 1 2)` is not evaluated into a literal here.
static const MacroNode* macro_literal_argument(
  const MacroNode *node,
  const MacroBinding *bindings
) {
  uint32_t depth = 0;
  while (node != NULL && node->kind == EXPR_NAME && depth < PARSER_MAX_DEPTH) {
    const MacroBinding *binding = find_macro_binding(bindings, node->text);
    if (binding == NULL) break;
    node = binding->value;
    bindings = binding->value_bindings;
    depth++;
  }
  return node;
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
  if (
    name == NULL ||
    name->kind != EXPR_STRING ||
    name->text == NULL ||
    name->text_length == 0 ||
    strlen(name->text) != name->text_length
  ) return parser_fail(parser, "(instruction) expects a literal string name");

  ProgramInstruction *instruction = malloc(sizeof(*instruction));
  if (instruction == NULL)
    return parser_fail(parser, "Unable to allocate program instruction");
  *instruction = (ProgramInstruction) {0};
  ProgramMetadata *metadata = parser->metadata;
  if (metadata->instructions_tail == NULL) metadata->instructions = instruction;
  else metadata->instructions_tail->next = instruction;
  metadata->instructions_tail = instruction;
  metadata->instructions_count++;
  if (!copy_macro_text(parser, name->text, name->text_length, &instruction->name))
    return false;

  if (parser->interpreter->storage.expression_source_locations != NULL) {
    instruction->has_source_location = true;
    instruction->source_location = node->location;
  }
  // The head is `instruction`, the second child is `"custom"`, and all
  // remaining children are instruction arguments (e.g. `n`). Resolve bound
  // names and require the resulting nodes to be literal strings or numbers.
  const MacroNode *source = name->next;
  while (source != NULL) {
    const MacroNode *value = macro_literal_argument(source, bindings);
    if (
      value == NULL ||
      (
        value->kind != EXPR_STRING &&
        value->kind != EXPR_U32 &&
        value->kind != EXPR_I32 &&
        value->kind != EXPR_F32
      )
    ) return parser_fail(parser, "(instruction) arguments must be literal strings or numbers");

    ProgramMetadataArg *arg = malloc(sizeof(*arg));
    if (arg == NULL)
      return parser_fail(parser, "Unable to allocate instruction argument");
    *arg = (ProgramMetadataArg) {0};
    if (instruction->args_tail == NULL) instruction->args = arg;
    else instruction->args_tail->next = arg;
    instruction->args_tail = arg;
    instruction->argc++;
    if (value->kind == EXPR_STRING) {
      char *copy = NULL;
      if (!copy_macro_text(parser, value->text, value->text_length, &copy))
        return false;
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
    source = source->next;
  }

  // A generated `(instruction "include-once")` obeys the same placement and
  // argument restrictions as a directly parsed declaration.
  if (strcmp(instruction->name, "include-once") == 0) {
    if (instruction->argc != 0)
      return parser_fail(parser, "(instruction \"include-once\") takes no arguments");
    if (parser->depth != parser->file_base_depth || parser->has_source_expressions)
      return parser_fail(
        parser,
        "(instruction \"include-once\") must precede source expressions "
        "and includes at file top level"
      );
    return register_include_once(parser);
  }
  return true;
}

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
  MacroNode **result
) {
  if (source->kind == EXPR_NAME) {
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
      const MacroBinding *binding = find_macro_binding(bindings, source->text);
      if (binding != NULL) {
        return clone_macro_syntax(
          parser,
          binding->value,
          binding->value_bindings,
          shadowed,
          result
        );
      }
    }
  }
  // Clone this one node and its children, not its `next` sibling. The caller
  // constructs the sibling chain, so a substitution never consumes adjacent arguments.
  MacroNode *node = malloc(sizeof(*node));
  if (node == NULL)
    return parser_fail(parser, "Unable to allocate macro expression");
  *node = (MacroNode) {
    .kind = source->kind,
    .data = source->data,
    .text_length = source->text_length,
    .location = source->location,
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
    if (!clone_macro_syntax(parser, child, bindings, shadowed, &copy)) {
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
  if (
    name == NULL ||
    name->kind != EXPR_STRING ||
    name->text == NULL ||
    name->text_length == 0 ||
    strlen(name->text) != name->text_length
  ) return parser_fail(parser, "Macro name must be a nonempty literal string");

  if (find_macro(parser->macros, name->text) != NULL)
    return parser_fail(parser, "Macro is already defined");

  // The list children are `macro`, `"inner"`, `(args "x")`, then `(+ x n)`.
  // The signature must be a list headed by the unquoted name `args`.
  const MacroNode *signature = name->next;
  if (
    signature == NULL ||
    signature->kind != EXPR_LIST ||
    signature->first_child == NULL ||
    signature->first_child->kind != EXPR_NAME ||
    strcmp(signature->first_child->text, "args") != 0
  ) return parser_fail(parser, "(macro) requires an (args …) declaration");

  MacroDefinition *definition = malloc(sizeof(*definition));
  if (definition == NULL)
    return parser_fail(parser, "Unable to allocate macro definition");
  *definition = (MacroDefinition) { .location = node->location };
  if (parser->macros->last == NULL) parser->macros->first = definition;
  else parser->macros->last->next = definition;
  parser->macros->last = definition;
  if (!copy_macro_text(parser, name->text, name->text_length, &definition->name))
    return false;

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
    MacroParameter *parameter = malloc(sizeof(*parameter));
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
  MacroNode *body_tail = NULL;
  for (
    const MacroNode *body = signature->next;
    body != NULL;
    body = body->next
  ) {
    MacroNode *copy = NULL;
    if (!clone_macro_syntax(parser, body, bindings, definition->parameters, &copy)) {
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
  return true;
}

static bool emit_macro_node(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  const MacroExpansionFrame *active,
  ParsedExpressions *result
);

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
static bool expand_macro(
  Parser *parser,
  const MacroDefinition *definition,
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

  // Count actual arguments, not the descendants of each argument AST.
  // `(expand-macro "foo" (+ 1 2) 30)` supplies exactly two arguments.
  size_t count = 0;
  for (
    const MacroNode *argument = arguments;
    argument != NULL;
    argument = argument->next
  ) {
    count++;
  }
  if (count != definition->parameter_count)
    return parser_fail(parser, "Macro argument count mismatch");

  // Pair the formal names with the actual AST nodes in declaration order.
  // Each binding borrows its argument and the caller’s environment. For
  // `(expand-macro "inner" x)` in an outer template, `x` may be resolved later
  // using `caller_bindings` rather than inner’s newly constructed bindings.
  MacroBinding *bindings = NULL;
  const MacroParameter *parameter = definition->parameters;
  const MacroNode *argument = arguments;
  while (parameter != NULL) {
    MacroBinding *binding = malloc(sizeof(*binding));
    if (binding == NULL) {
      parser_fail(parser, "Unable to allocate macro binding");
      goto fail;
    }
    *binding = (MacroBinding) {
      .name = parameter->name,
      .value = argument,
      .value_bindings = caller_bindings,
      .next = bindings,
    };
    bindings = binding;
    parameter = parameter->next;
    argument = argument->next;
  }

  // Record this invocation’s call and definition locations. All ordinary
  // expressions emitted in this invocation can share this registry-owned trace;
  // a nested invocation creates its own trace linked to this one.
  const MacroExpansionTrace *trace = active != NULL ? active->trace : NULL;
  if (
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
  };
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

  // Only free the temporary bindings here; the definition and argument trees
  // still belong to their original owners.
  while (bindings != NULL) {
    MacroBinding *next = bindings->next;
    wipe_memory(bindings, sizeof(*bindings));
    free(bindings);
    bindings = next;
  }
  return true;

  fail:
    record_macro_parse_trace(parser, call_location);
    while (bindings != NULL) {
      MacroBinding *next = bindings->next;
      wipe_memory(bindings, sizeof(*bindings));
      free(bindings);
      bindings = next;
    }
    return false;
}

// Expand a single temporary AST node into zero or more runtime expressions.
// For `(+ x x)` with `x` bound to `(* 2 3)`, emit `(+ (* 2 3) (* 2 3))`.
// Special parse-time forms are processed here instead of becoming runtime nodes.
static bool emit_macro_node(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  const MacroExpansionFrame *active,
  ParsedExpressions *result
) {
  *result = (ParsedExpressions) { .first = EXPR_NONE, .last = EXPR_NONE };
  // Only unquoted name nodes can be parameter references: `x` can be replaced
  // by a complete AST, while `"x"` remains a literal string. Function-name
  // positions are treated just like other name nodes.
  if (node->kind == EXPR_NAME) {
    const MacroBinding *binding = find_macro_binding(bindings, node->text);
    if (binding != NULL) {
      // An argument is supplied by the caller, not by this macro’s body.
      // Nested invocations inside an argument may legally use this same macro.
      // Preserve source provenance while excluding the current macro from the
      // body-recursion check for the argument’s own syntax tree.
      MacroExpansionFrame argument_frame = {
        .macro = NULL,
        .previous = active != NULL ? active->previous : NULL,
        .trace = active != NULL ? active->trace : NULL,
      };
      return emit_macro_node(
        parser,
        binding->value,
        binding->value_bindings,
        active != NULL ? &argument_frame : NULL,
        result
      );
    }
  }

  if (node->kind == EXPR_LIST) {
    const MacroNode *head = node->first_child;
    // Expand a nested call stored in the body, e.g. `(expand-macro "inner" x)`.
    // The string node names the macro; subsequent siblings are actual arguments.
    if (
      head != NULL &&
      head->kind == EXPR_NAME &&
      strcmp(head->text, "expand-macro") == 0
    ) {
      const MacroNode *name = head->next;
      if (
        name == NULL ||
        name->kind != EXPR_STRING ||
        name->text == NULL ||
        name->text_length == 0 ||
        strlen(name->text) != name->text_length
      )
        return parser_fail(parser, "(expand-macro) requires a literal string name");
      const MacroDefinition *definition = find_macro(parser->macros, name->text);
      if (definition == NULL)
        return parser_fail(parser, "Macro is not defined before expansion");
      return expand_macro(
        parser,
        definition,
        name->next,
        bindings,
        node->location,
        active,
        result
      );
    }
    // `(instruction "custom" x)` and `(macro "inner" (args) 42)` have
    // parse-time effects, but their wrappers contribute no runtime expressions.
    if (head != NULL && head->kind == EXPR_NAME && strcmp(head->text, "instruction") == 0) {
      return emit_macro_instruction(parser, node, bindings);
    }
    if (head != NULL && head->kind == EXPR_NAME && strcmp(head->text, "macro") == 0) {
      return emit_macro_definition(parser, node, bindings);
    }
    // Process a generated include such as `(include "other.lisp")` when
    // include-aware parsing is enabled. Its path must be a literal string.
    if (
      head != NULL &&
      head->kind == EXPR_NAME &&
      strcmp(head->text, "include") == 0 &&
      parser->includes != NULL
    ) {
      const MacroNode *path = head->next;
      if (
        path == NULL ||
        path->kind != EXPR_STRING ||
        path->text == NULL ||
        path->text_length == 0 ||
        strlen(path->text) != path->text_length ||
        path->next != NULL
      ) return parser_fail(parser, "(include) expects exactly one literal string path");
      // Resolve and attribute the include to the actual expansion site,
      // rather than to the source file holding the macro’s template.
      ExpressionSourceLocation site = macro_source_location(parser);
      Parser included_parser = *parser;
      included_parser.active_macro = active;
      return parse_include_file(
        &included_parser,
        path->text,
        site.byte_offset,
        site.line,
        site.column,
        result
      );
    }
    // Select a generated compile-time branch, e.g. `(when-defined "DEBUG" x)`.
    // The flag name must be literal; only the selected body is emitted, with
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
      if (
        name == NULL ||
        name->kind != EXPR_STRING ||
        name->text == NULL ||
        name->text_length == 0 ||
        strlen(name->text) != name->text_length
      )
        return parser_fail(parser, "Compile-time condition expects a literal string flag name");
      bool defined = false;
      const ParseTimeDefinition *flag = parser->definitions;
      while (flag != NULL) {
        if (flag->name != NULL && strcmp(flag->name, name->text) == 0) {
          defined = true;
          break;
        }
        flag = flag->next;
      }
      bool wanted = strcmp(head->text, "when-defined") == 0;
      if (defined == wanted) {
        const MacroNode *child = name->next;
        while (child != NULL) {
          ParsedExpressions added = { .first = EXPR_NONE, .last = EXPR_NONE };
          if (!emit_macro_node(parser, child, bindings, active, &added)) return false;
          append_expressions(parser->interpreter, result, added);
          child = child->next;
        }
      }
      return true;
    }
  }

  // Expanded list depth is bounded just like directly parsed source lists.
  // Transparent macro calls and compile-time conditions add no list level.
  if (node->kind == EXPR_LIST && parser->depth >= PARSER_MAX_DEPTH)
    return parser_fail(parser, "Maximum nesting depth exceeded");

  // Ordinary syntax becomes an interpreter expression here. Numeric data is
  // copied directly; names and strings receive their own runtime text storage.
  uint32_t index = EXPR_NONE;
  if (!new_expression(parser, node->kind, &index)) return false;
  Expression *expression = &parser->interpreter->storage.expressions[index];
  expression->data = node->data;
  if (node->kind == EXPR_STRING || node->kind == EXPR_NAME) {
    if (!allocate_text(parser, node->text, node->text_length, &expression->data))
      return false;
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
      if (!set_expression_macro_trace(parser->includes->registry, index, active->trace))
        return parser_fail(parser, "Unable to record macro expression trace");
    }
  }
  *result = (ParsedExpressions) { .first = index, .last = index };

  // Emit children of an ordinary list such as `(+ x x)`. Each child may expand
  // to multiple siblings, so append ranges rather than assuming one output node.
  if (node->kind == EXPR_LIST) {
    parser->depth++;
    ParsedExpressions children = { .first = EXPR_NONE, .last = EXPR_NONE };
    const MacroNode *child = node->first_child;
    while (child != NULL) {
      ParsedExpressions added = { .first = EXPR_NONE, .last = EXPR_NONE };
      if (!emit_macro_node(parser, child, bindings, active, &added)) {
        parser->depth--;
        return false;
      }
      append_expressions(parser->interpreter, &children, added);
      child = child->next;
    }
    parser->depth--;
    expression->first_child = children.first;
  }
  return true;
}

// Parse a source-level call such as `(expand-macro "foo" 20 (+ 1 2))`.
// Resolve `foo`, collect the two actual arguments as raw ASTs, then expand
// the template in their context. The call itself has no runtime expression.
static bool parse_macro_expansion(Parser *parser, ParsedExpressions *result) {
  ExpressionSourceLocation call_location = macro_source_location(parser);
  Parser call_parser = *parser;
  advance(parser); // `(`
  if (!skip_layout(parser)) return false;
  const char keyword[] = "expand-macro";
  // -1 to exclude `\0` coming from the C string literal.
  for (size_t i = 0; i < sizeof(keyword) - 1u; ++i) advance(parser);
  if (!skip_layout(parser)) return false;

  // Read `"foo"` and look up its earlier definition before parsing arguments.
  char *name = NULL;
  if (!parse_macro_name(parser, &name)) return false;
  const MacroDefinition *definition = find_macro(parser->macros, name);
  wipe_memory(name, strlen(name) + 1u); // +1 to include `\0`
  free(name);
  if (definition == NULL)
    return parser_fail(parser, "Macro is not defined before expansion");

  // Collect `20` and `(+ 1 2)` as two sibling `MacroNode`s. The second argument
  // has three children, but counts as one actual argument. No evaluation occurs.
  MacroNode *arguments = NULL;
  MacroNode *tail = NULL;
  for (;;) {
    if (!skip_layout(parser)) goto fail;
    if (parser->position >= parser->length) {
      parser_fail(parser, "Unterminated (expand-macro) list");
      goto fail;
    }
    if (current_char(parser) == ')') {
      advance(parser);
      break;
    }
    MacroNode *argument = NULL;
    if (!parse_macro_node(parser, &argument)) {
      if (argument != NULL) {
        if (tail == NULL) arguments = argument;
        else tail->next = argument;
      }
      goto fail;
    }
    if (tail == NULL) arguments = argument;
    else tail->next = argument;
    tail = argument;
  }

  // Use the saved call-site parser for expansion diagnostics and relative
  // includes, while the original parser has advanced past the closing `)`.
  // The call expression itself has no runtime node. Its children are cloned
  // into the surrounding list or program directly.
  bool success = expand_macro(
    &call_parser,
    definition,
    arguments,
    NULL,
    call_location,
    parser->active_macro,
    result
  );
  // The expansion no longer needs its borrowed arguments; free their trees
  // on both success and failure.
  free_macro_nodes(arguments);
  return success;

  fail:
    free_macro_nodes(arguments);
    return false;
}

// A hack to suppress warnings about unused `static`s.
#ifndef PARSE_IMPLEMENTATION
typeof(&free_macro_context) free_macro_context_ref = &free_macro_context;
typeof(&parse_macro_definition) parse_macro_definition_ref = &parse_macro_definition;
typeof(&parse_macro_expansion) parse_macro_expansion_ref = &parse_macro_expansion;
#endif
