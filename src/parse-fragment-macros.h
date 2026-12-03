// Parse-time AST macros. This file is intentionally included by parse.c: it
// shares the parser’s lexical primitives but owns no evaluator state.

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
static bool parse_macro_node(Parser *parser, MacroNode **result) {
  if (!skip_layout(parser)) return false;
  if (parser->position >= parser->length || current_char(parser) == ')')
    return parser_fail(parser, "Expected a macro expression");

  MacroNode *node = malloc(sizeof(*node));
  if (node == NULL) return parser_fail(parser, "Unable to allocate macro expression");
  *node = (MacroNode) { .location = macro_source_location(parser) };
  *result = node; // The owner retains partial nodes for cleanup on failure.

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

  char text[EXPR_TEXT_SIZE] = {'\0'};
  size_t length = 0;
  if (current_char(parser) == '"') {
    if (!parse_string_text(parser, &text, &length)) return false;
    node->kind = EXPR_STRING;
    node->text_length = length;
    return copy_macro_text(parser, text, length, &node->text);
  }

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
  if (length >= SYMBOL_NAME_SIZE)
    return parser_fail(parser, "Macro name exceeds SYMBOL_NAME_SIZE");
  node->kind = EXPR_NAME;
  node->text_length = length;
  return copy_macro_text(parser, text, length, &node->text);
}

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

  // Parse macro name.
  if (!parse_macro_name(parser, &definition->name)) return false;
  if (find_macro(parser->macros, definition->name) != definition)
    return parser_fail(parser, "Macro is already defined");

  if (!skip_layout(parser)) return false;

  if (current_char(parser) != '(')
    return parser_fail(parser, "(macro) requires an (args …) declaration");
  advance(parser); // `(` of expected opening `(args)`
  if (!skip_layout(parser)) return false;

  // Confirm `(args)` declaration.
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

  // Parse all expressions of the macro body.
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
static bool clone_macro_syntax(
  Parser *parser,
  const MacroNode *source,
  const MacroBinding *bindings,
  const MacroParameter *shadowed,
  MacroNode **result
) {
  if (source->kind == EXPR_NAME) {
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
static bool expand_macro(
  Parser *parser,
  const MacroDefinition *definition,
  const MacroNode *arguments,
  const MacroBinding *caller_bindings,
  ExpressionSourceLocation call_location,
  const MacroExpansionFrame *active,
  ParsedExpressions *result
) {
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
  const MacroNode *body = definition->body;
  while (body != NULL) {
    ParsedExpressions added = { .first = EXPR_NONE, .last = EXPR_NONE };
    if (!emit_macro_node(parser, body, bindings, &expansion, &added)) goto fail;
    append_expressions(parser->interpreter, result, added);
    body = body->next;
  }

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

static bool emit_macro_node(
  Parser *parser,
  const MacroNode *node,
  const MacroBinding *bindings,
  const MacroExpansionFrame *active,
  ParsedExpressions *result
) {
  *result = (ParsedExpressions) { .first = EXPR_NONE, .last = EXPR_NONE };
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
    if (head != NULL && head->kind == EXPR_NAME && strcmp(head->text, "instruction") == 0) {
      return emit_macro_instruction(parser, node, bindings);
    }
    if (head != NULL && head->kind == EXPR_NAME && strcmp(head->text, "macro") == 0) {
      return emit_macro_definition(parser, node, bindings);
    }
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

  uint32_t index = EXPR_NONE;
  if (!new_expression(parser, node->kind, &index)) return false;
  Expression *expression = &parser->interpreter->storage.expressions[index];
  expression->data = node->data;
  if (node->kind == EXPR_STRING || node->kind == EXPR_NAME) {
    if (!allocate_text(parser, node->text, node->text_length, &expression->data))
      return false;
  }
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

static bool parse_macro_expansion(Parser *parser, ParsedExpressions *result) {
  ExpressionSourceLocation call_location = macro_source_location(parser);
  Parser call_parser = *parser;
  advance(parser); // `(`
  if (!skip_layout(parser)) return false;
  const char keyword[] = "expand-macro";
  // -1 to exclude `\0` coming from the C string literal.
  for (size_t i = 0; i < sizeof(keyword) - 1u; ++i) advance(parser);
  if (!skip_layout(parser)) return false;

  char *name = NULL;
  if (!parse_macro_name(parser, &name)) return false;
  const MacroDefinition *definition = find_macro(parser->macros, name);
  wipe_memory(name, strlen(name) + 1u); // +1 to include `\0`
  free(name);
  if (definition == NULL)
    return parser_fail(parser, "Macro is not defined before expansion");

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
