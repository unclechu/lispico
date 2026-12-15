// Parse-time AST macros. This file is intentionally included by parse.c: it
// shares the parser’s lexical primitives but owns no evaluator state.

// Example of the two stages of expansion:
//   (macro "twice" (args "x") (+ x x))
//   (expand-macro "twice" (+ 1 2))
// First parse the template and actual argument into temporary `MacroNode` trees.
// Then bind `x` to `(+ 1 2)` and emit `(+ (+ 1 2) (+ 1 2))` into interpreter
// storage. Only the emitted expressions are evaluated, not the macro machinery.

#include "parse-fragment-macro-expansion.h"

// A hack to deal with the warnings for `static` signatures without definition.
#ifdef PARSE_IMPLEMENTATION
#  define PARSE_PRIVATE static
#else
#  define PARSE_PRIVATE extern
#endif

PARSE_PRIVATE bool skip_layout(Parser *parser);
PARSE_PRIVATE char current_char(const Parser *parser);
PARSE_PRIVATE void advance(Parser *parser);
PARSE_PRIVATE bool parse_string_text(Parser *parser, char (*text)[EXPR_TEXT_SIZE], size_t *length);
PARSE_PRIVATE bool is_atom_delimiter(const Parser *parser);

#undef PARSE_PRIVATE

// Parse a raw syntax tree, not an expression-table node. Parse-time operations
// inside the syntax are deferred until the macro is actually expanded.
// Parse one complete expression, e.g. `(+ x 1)`, `x`, `"hello"` or `42`.
// Used for both macro body expressions and actual arguments of `(expand-macro …)`.
// The caller owns `*result` even if parsing fails after allocating a node.
static bool parse_macro_node(Parser *parser, MacroNode **result) {
  if (!skip_layout(parser)) return false;
  if (parser->position >= parser->length || current_char(parser) == ')')
    return parser_fail(parser, "Expected a macro expression");

  MacroNode *node = memory_allocate(&parser->interpreter->memory, sizeof(*node));
  if (node == NULL) return parser_fail(parser, "Unable to allocate macro expression");
  *node = (MacroNode) { .location = macro_source_location(parser) };
  *result = node; // The owner retains partial nodes for cleanup on failure.

  // Parse a list like `(+ x 1)`: store `+`, `x` and `1` as three sibling
  // children. Nested lists are recursively parsed as single child nodes.
  if (current_char(parser) == '(') {
    // Raw template lists also count towards the combined nesting limit.
    if (parser->depth >= (PARSER_MAX_DEPTH - parser->splice_depth))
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
    if (parse_number_text_with_memory(
      &parser->interpreter->memory,
      atom,
      TYPE_VOID,
      &number
    ) != NUMBER_PARSE_OK)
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
    node->text_length = length;
    return copy_macro_text(parser, text, length, &node->text);
  }
  // Non-numeric atoms become EXPR_NAME nodes, e.g. `x` or `+`.
  // Whether `x` is a parameter reference is decided later, during expansion.
  if (length >= SYMBOL_NAME_SIZE)
    return parser_fail(parser, "Macro name exceeds SYMBOL_NAME_SIZE");
  node->kind = EXPR_NAME;
  node->text_length = length;
  return copy_macro_text(parser, text, length, &node->text);
}

// Parse and resolve one name/path operand, without parsing the directive body.
// Copy the result before freeing the raw syntax or temporary parse-time value.
static bool parse_restricted_string(
  Parser *parser,
  const char *invalid,
  const char *invalid_bytes,
  char **text
) {
  if (!skip_layout(parser)) return false;
  if (parser->position >= parser->length || current_char(parser) == ')')
    return parser_fail(parser, invalid);
  bool preserve = parser->definitions->preserve_retired;
  MacroNode *checkpoint = parser->macros->temporary_syntax;
  MacroNode *node = NULL;
  MacroLiteral literal = {0};
  bool success = parse_macro_node(parser, &node);
  if (success) success = resolve_directive_string(
    parser,
    node,
    source_macro_bindings(parser),
    invalid,
    invalid_bytes,
    &literal
  );
  if (success) success = copy_macro_text(
    parser,
    literal.node.text,
    literal.node.text_length,
    text
  );
  clean_macro_literal(&parser->interpreter->memory, &literal);
  free_macro_nodes(&parser->interpreter->memory, node);
  release_macro_temporaries(parser, checkpoint, preserve);
  return success;
}

// Parse a quoted formal parameter such as `"a"` in `(args "a" "b")`.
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
// expression. A body can be empty, but an argument declaration is required,
// either `(args …)` or `(var-args …)`.
[[maybe_unused]]
static bool parse_macro_definition(Parser *parser, ParsedExpressions *result) {
  ExpressionSourceLocation location = macro_source_location(parser);
  advance(parser); // `(`
  if (!skip_layout(parser)) return false;

  const char keyword[] = "macro";
  // -1 to exclude `\0` coming from the C string literal.
  for (size_t i = 0; i < sizeof(keyword) - 1u; ++i) advance(parser);
  if (!skip_layout(parser)) return false;

  MacroDefinition *definition = memory_allocate(&parser->interpreter->memory, sizeof(*definition));
  if (definition == NULL) return parser_fail(parser, "Unable to allocate macro definition");
  *definition = (MacroDefinition) { .location = location };
  // Link immediately so failure cleanup also handles incomplete definitions.
  if (parser->macros->last == NULL) parser->macros->first = definition;
  else parser->macros->last->next = definition;
  parser->macros->last = definition;

  // Resolve the name now; the newly declared parameters are not yet bound.
  if (!parse_restricted_string(
    parser,
    "Macro name must resolve to a string",
    "Macro name must be nonempty and contain no null bytes",
    &definition->name
  )) return false;

  if (!skip_layout(parser)) return false;

  const char *invalid_declaration =
    "(macro) requires an (args …) declaration or a (var-args …) declaration";
  if (current_char(parser) != '(') return parser_fail(parser, invalid_declaration);
  advance(parser); // `(` of the argument declaration
  if (!skip_layout(parser)) return false;

  // Accept either fixed or variadic declarations, as with runtime functions.
  definition->variadic = current_char(parser) == 'v';
  const char *args_keyword = definition->variadic ? "var-args" : "args";
  for (size_t i = 0; args_keyword[i] != '\0'; ++i) {
    if (current_char(parser) != args_keyword[i])
      return parser_fail(parser, invalid_declaration);
    advance(parser);
  }
  if (!is_atom_delimiter(parser)) return parser_fail(parser, invalid_declaration);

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
    MacroParameter *parameter = memory_allocate(&parser->interpreter->memory, sizeof(*parameter));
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
      return publish_macro(parser, definition);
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

// Parse a source-level call such as `(expand-macro "foo" 20 (+ 1 2))`.
// Resolve `foo`, collect the two actual arguments as raw ASTs, then expand
// the template in their context. The call itself has no runtime expression.
[[maybe_unused]]
static bool parse_macro_expansion(Parser *parser, ParsedExpressions *result) {
  ExpressionSourceLocation call_location = macro_source_location(parser);
  Parser call_parser = *parser;
  advance(parser); // `(`
  if (!skip_layout(parser)) return false;
  const char keyword[] = "expand-macro";
  // -1 to exclude `\0` coming from the C string literal.
  for (size_t i = 0; i < sizeof(keyword) - 1u; ++i) advance(parser);
  if (!skip_layout(parser)) return false;

  // Resolve the name and look up its earlier definition before parsing arguments.
  char *name = NULL;
  if (!parse_restricted_string(
    parser,
    "(expand-macro) requires a parse-time string name",
    "Macro name must be nonempty and contain no null bytes",
    &name
  )) return false;
  MacroDefinition *definition =
    parse_time_kind(parser, source_macro_bindings(parser), name) == PARSE_TIME_MACRO_KIND
      ? find_macro(parser->macros, name)
      : NULL;
  memory_shred(&parser->interpreter->memory, name, strlen(name) + 1u); // +1 to include `\0`
  memory_deallocate(&parser->interpreter->memory, name);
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
  // into the surrounding list or program directly. The shared expander
  // resolves explicit argument splices before binding the actuals.
  bool success = expand_macro(
    &call_parser,
    definition,
    arguments,
    source_macro_bindings(parser),
    call_location,
    parser->active_macro,
    result
  );
  // The expansion no longer needs its borrowed arguments; free their trees
  // on both success and failure.
  free_macro_nodes(&parser->interpreter->memory, arguments);
  return success;

  fail:
    free_macro_nodes(&parser->interpreter->memory, arguments);
    return false;
}

// Parse descend, conditions, diagnostic forms and definitions as raw
// syntax. Restricted operands must not emit ordinary calls or apply parse-time
// effects before the shared resolver has decided whether they are supported
// or reached.
[[maybe_unused]]
static bool parse_literal_form(Parser *parser, ParsedExpressions *result) {
  Parser site = *parser;
  MacroNode *node = NULL;
  bool success = parse_macro_node(parser, &node);
  if (success) {
    success = emit_macro_node(
      &site,
      node,
      source_macro_bindings(parser),
      parser->active_macro,
      result
    );
    // The raw emitter uses the saved source position, but selected ordinary
    // expressions must affect subsequent include-once placement in this file.
    parser->has_source_expressions = site.has_source_expressions;
  }
  free_macro_nodes(&parser->interpreter->memory, node);
  return success;
}
