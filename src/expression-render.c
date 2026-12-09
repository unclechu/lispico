#include <ctype.h>
#include <float.h>
#include <inttypes.h>
#include <string.h>

#include "expression-render.h"
#include "number.h"
#include "storage.h"
#include "wipe-memory.h"

// Both renderers use the same literal reconstruction rules. Only the syntax
// used to construct the expressions and escape the byte strings differs.
typedef struct {
  const Interpreter *interpreter;
  FILE *stream;
  char (*error)[ERR_MSG_SIZE];
  bool confetti;
  bool failed;
  bool restricted; // Instruction operands already use restricted evaluation.
  uint32_t remaining;
} RenderContext;

static bool render_fail(RenderContext *context, const char *message) {
  if (!context->failed && context->error != NULL)
    snprintf(*context->error, ERR_MSG_SIZE, "%s", message);
  context->failed = true;
  return false;
}

static bool write_text(RenderContext *context, const char *text) {
  if (context->failed) return false;
  if (fputs(text, context->stream) == EOF)
    return render_fail(context, "Unable to write rendered expressions");
  return true;
}

static bool write_byte(RenderContext *context, unsigned char byte) {
  if (context->failed) return false;
  if (fputc(byte, context->stream) == EOF)
    return render_fail(context, "Unable to write rendered expressions");
  return true;
}

static bool indent(RenderContext *context, uint32_t depth) {
  for (uint32_t i = 0; i < depth; ++i) {
    if (!write_text(context, "  ")) return false;
  }
  return true;
}

static bool line(RenderContext *context, uint32_t depth) {
  return write_byte(context, '\n') && indent(context, depth);
}

// Reconstruction notes are comments, never part of a reconstructed value.
static bool reconstruction_note(RenderContext *context, const char *note, uint32_t depth) {
  return (
    write_text(context, context->confetti ? "# " : "; ") &&
    write_text(context, note) &&
    line(context, depth)
  );
}

// Confetti removes its native escape layer before Lispico decodes the string.
// Escape the backslashes and quotes of the Lispico representation once more.
static bool string_byte(RenderContext *context, unsigned char byte) {
  if (context->confetti && (byte == '\\' || byte == '"')) {
    if (!write_byte(context, '\\')) return false;
  }
  return write_byte(context, byte);
}

static bool string_escape(RenderContext *context, const char *escape) {
  for (const char *c = escape; *c != '\0'; ++c) {
    if (!string_byte(context, (unsigned char)*c)) return false;
  }
  return true;
}

static bool string_fragment(RenderContext *context, const char *text, size_t length) {
  if (!write_byte(context, '"')) return false;
  for (size_t i = 0; i < length; ++i) {
    unsigned char byte = (unsigned char)text[i];
    const char *escape = NULL;
    switch (byte) {
      case '\0': escape = "\\0"; break;
      case '\n': escape = "\\n"; break;
      case '\r': escape = "\\r"; break;
      case '\t': escape = "\\t"; break;
      case '\\': escape = "\\\\"; break;
      case '"': escape = "\\\""; break;
      default: break;
    }
    if (escape != NULL) {
      if (!string_escape(context, escape)) return false;
    } else if (byte < 32u || byte >= 127u) {
      // Encoding arbitrary bytes also avoids Confetti’s UTF-8 and bidi checks.
      // Each escape consumes exactly two hexadecimal digits on reparsing.
      char encoded[5] = {0}; // Backslash, x, two digits and terminating NUL.
      snprintf(encoded, sizeof(encoded), "\\x%02X", (unsigned int)byte);
      bool success = string_escape(context, encoded);
      wipe_memory(encoded, sizeof(encoded));
      if (!success) return false;
    } else if (!string_byte(context, byte)) return false;
  }
  return write_byte(context, '"');
}

// An ordinary AST expression needs an explicit bridge to restricted evaluation.
// Instructions already evaluate their operands, so they need no wrapper.
static bool begin_reconstruction(RenderContext *context) {
  if (context->restricted) return true;
  return write_text(context, context->confetti ? "descend {" : "(descend ");
}

static bool end_reconstruction(RenderContext *context) {
  if (context->restricted) return true;
  return write_byte(context, context->confetti ? '}' : ')');
}

static bool render_string(
  RenderContext *context,
  const char *text,
  size_t length,
  uint32_t depth
) {
  if (text == NULL && length != 0)
    return render_fail(context, "Missing rendered string bytes");
  // Reserve one byte for the parser’s terminating NUL. Longer strings are
  // reconstructed by concatenation during parsing, not by a runtime call.
  size_t capacity = EXPR_TEXT_SIZE - 1u;
  if (length <= capacity) return string_fragment(context, text, length);
  if (!reconstruction_note(context, "Recreating a long string.", depth)) return false;
  if (!begin_reconstruction(context)) return false;
  if (!write_text(context, context->confetti ? "str {" : "(str")) return false;
  for (size_t offset = 0; offset < length;) {
    size_t fragment = length - offset;
    if (fragment > capacity) fragment = capacity;
    if (!line(context, depth + 1u)) return false;
    if (!string_fragment(context, text + offset, fragment)) return false;
    offset += fragment;
  }
  if (context->confetti && !line(context, depth)) return false;
  return (
    write_byte(context, context->confetti ? '}' : ')') &&
    end_reconstruction(context)
  );
}

// Restrict direct name spelling to safe ASCII atoms in both languages.
// Everything else can be reconstructed losslessly via `type` and `descend`.
static bool bare_name(const char *text, size_t length) {
  if (length == 0 || length >= SYMBOL_NAME_SIZE) return false;
  String atom = { .data = text, .length = length };
  if (is_number_start(atom)) return false;
  for (size_t i = 0; i < length; ++i) {
    unsigned char byte = (unsigned char)text[i];
    if (byte >= 127u || byte <= 32u) return false;
    if (strchr(
      "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-+*/<>=!%&|^~?",
      byte
    ) == NULL) return false;
  }
  return true;
}

static bool parser_directive(const char *name) {
  static const char *const names[] = {
    "include",
    "instruction",
    "define",
    "undefine",
    "when-defined",
    "when-not-defined",
    "macro",
    "expand-macro",
    "seq",
    "descend",
    "macro-get-arg",
    "error",
    "macro-assert",
    "macro-defer",
    "macro-if",
    "macro-repeat",
    "macro-while",
  };
  for (size_t i = 0; i < sizeof(names) / sizeof(*names); ++i) {
    if (strcmp(name, names[i]) == 0) return true;
  }
  return false;
}

static bool confetti_plain_head(const char *name, size_t length) {
  if (!bare_name(name, length) || parser_directive(name)) return false;
  // These names have syntax-specific handling even when used as prefix calls.
  static const char *const special[] = {
    "id",
    "expr",
    "operator",
    "if",
    "else",
    "then",
    "fn",
    "repeat",
    "while",
    "with-context",
  };
  for (size_t i = 0; i < sizeof(special) / sizeof(*special); ++i) {
    if (strcmp(name, special[i]) == 0) return false;
  }
  // Operators at the start of neighboring directives can join into an infix
  // expression. Use `expr` for such heads, including aliases like `%` and `**`.
  return isalpha((unsigned char)name[0]) || name[0] == '_';
}

static bool render_name(
  RenderContext *context,
  const char *name,
  size_t length,
  uint32_t depth,
  bool head
) {
  if (length == 0 || length >= SYMBOL_NAME_SIZE || memchr(name, '\0', length) != NULL)
    return render_fail(context, "Invalid expression name");
  if (bare_name(name, length) && (!head || !parser_directive(name))) {
    if (context->confetti && !write_text(context, "id ")) return false;
    return write_text(context, name);
  }
  if (!reconstruction_note(context, "Recreating a literal name.", depth)) return false;
  // Use numeric type IDs so CLI overrides of `name` cannot affect reparsing.
  if (!begin_reconstruction(context)) return false;
  if (!write_text(context, context->confetti ? "type 100 " : "(type 100 "))
    return false;
  if (!render_string(context, name, length, depth)) return false;
  return (
    (context->confetti || write_byte(context, ')')) &&
    end_reconstruction(context)
  );
}

// A binary32 exponent of all ones denotes infinity or NaN. A zero exponent
// with a nonzero fraction denotes a subnormal. Inspect the representation
// without converting signaling NaNs to another floating-point type.
static bool f32_requires_reconstruction(uint32_t bits) {
  uint32_t exponent = bits & UINT32_C(0x7F800000);
  uint32_t fraction = bits & UINT32_C(0x007FFFFF);
  return (
    exponent == UINT32_C(0x7F800000) ||
    (exponent == 0 && fraction != 0)
  );
}

static bool render_number(
  RenderContext *context,
  uint32_t kind,
  uint32_t bits,
  uint32_t depth
) {
  char text[96] = {0};
  bool reconstruct = false;
  if (kind == EXPR_U32) {
    snprintf(text, sizeof(text), "%" PRIu32, bits);
  } else if (kind == EXPR_I32) {
    int32_t number = 0;
    memcpy(&number, &bits, sizeof(number));
    if (number >= 0) {
      // A nonnegative integer literal is inferred as u32, so restore i32.
      if (!reconstruction_note(context, "Recreating a nonnegative i32 value.", depth))
        return false;
      reconstruct = true;
      snprintf(
        text,
        sizeof(text),
        context->confetti ? "type 2 %" PRId32 : "(type 2 %" PRId32 ")",
        number
      );
    } else snprintf(text, sizeof(text), "%" PRId32, number);
  } else {
    if (f32_requires_reconstruction(bits)) {
      if (!reconstruction_note(context, "Recreating exact f32 bits.", depth)) return false;
      reconstruct = true;
      snprintf(
        text,
        sizeof(text),
        context->confetti
          ? "bit-cast 3 0x%08" PRIX32
          : "(bit-cast 3 0x%08" PRIX32 ")",
        bits
      );
    } else {
      float number = 0.0f;
      memcpy(&number, &bits, sizeof(number));
      snprintf(text, sizeof(text), "%.*g", FLT_DECIMAL_DIG, (double)number);
      if (strpbrk(text, ".eE") == NULL) strcat(text, ".0");
    }
  }
  bool success = (
    (!reconstruct || begin_reconstruction(context)) &&
    write_text(context, text) &&
    (!reconstruct || end_reconstruction(context))
  );
  wipe_memory(text, sizeof(text));
  return success;
}

static const Expression* expression_at(RenderContext *context, uint32_t index) {
  if (index >= context->interpreter->expression_count) {
    render_fail(context, "Invalid rendered expression index");
    return NULL;
  }
  return &context->interpreter->storage.expressions[index];
}

static const ExpressionAllocation* expression_text(
  RenderContext *context,
  const Expression *expression
) {
  const ExpressionAllocation *text = get_expression_allocation(
    context->interpreter,
    expression->data
  );
  if (text == NULL || text->data == NULL || text->size <= text->length) {
    render_fail(context, "Invalid rendered expression text allocation");
    return NULL;
  }
  const char *data = text->data;
  if (data[text->length] != '\0') {
    render_fail(context, "Unterminated rendered expression text");
    return NULL;
  }
  return text;
}

static bool render_expression(
  RenderContext *context,
  uint32_t index,
  uint32_t depth,
  bool head
);

// A compact Lispico list is safe when all children are short, ordinary atoms.
// Larger expressions retain their tree structure with one child per line.
static bool compact_list(RenderContext *context, uint32_t first, uint32_t depth) {
  size_t width = ((size_t)depth * 2u) + 2u; // Indentation and both parentheses.
  uint32_t remaining = context->interpreter->expression_count;
  for (uint32_t index = first; index != EXPR_NONE;) {
    if (remaining == 0) return false;
    remaining--;
    const Expression *child = expression_at(context, index);
    if (child == NULL) return false;
    if (child->kind == EXPR_LIST || child->kind == EXPR_ARRAY) return false;
    if (child->kind == EXPR_I32) {
      int32_t value = 0;
      memcpy(&value, &child->data, sizeof(value));
      if (value >= 0) return false;
    }
    if (child->kind == EXPR_F32 && f32_requires_reconstruction(child->data)) return false;
    if (child->kind == EXPR_NAME || child->kind == EXPR_STRING) {
      const ExpressionAllocation *text = expression_text(context, child);
      if (text == NULL || text->length > 60u) return false;
      // Use a conservative estimate for escaping and reconstruction.
      if (child->kind == EXPR_NAME) {
        if (!bare_name(text->data, text->length) || parser_directive(text->data)) return false;
        width += text->length + 1u;
      } else {
        width += ((size_t)text->length * 4u) + 3u;
      }
    } else width += 16u;
    if (width > 80u) return false;
    index = child->next;
  }
  return true;
}

// Inline Confetti arguments cannot include operator atoms or reconstructed
// expressions: either could change the translator’s call grouping.
static bool compact_confetti_arguments(RenderContext *context, uint32_t first, uint32_t depth) {
  if (!compact_list(context, first, depth)) return false;
  for (uint32_t index = first; index != EXPR_NONE;) {
    const Expression *item = expression_at(context, index);
    if (item == NULL) return false;
    if (item->kind == EXPR_NAME) {
      const ExpressionAllocation *name = expression_text(context, item);
      if (name == NULL || !confetti_plain_head(name->data, name->length)) return false;
      const char *text = name->data;
      if (strpbrk(text, "+*/<>=!%&|^~?") != NULL) return false;
    }
    index = item->next;
  }
  return true;
}

static bool render_list(RenderContext *context, const Expression *expression, uint32_t depth) {
  uint32_t child = expression->first_child;
  if (context->confetti) {
    const Expression *first = child == EXPR_NONE ? NULL : expression_at(context, child);
    if (context->failed) return false;
    const ExpressionAllocation *name = NULL;
    if (first != NULL && first->kind == EXPR_NAME) name = expression_text(context, first);
    if (context->failed) return false;
    bool plain = name != NULL && confetti_plain_head(name->data, name->length);
    if (plain) {
      if (context->remaining == 0) return render_fail(context, "Cyclic expression tree");
      context->remaining--;
      if (!write_text(context, name->data)) return false;
      child = first->next;
      if (child == EXPR_NONE) return true;
      if (compact_confetti_arguments(context, child, depth + 1u)) {
        while (child != EXPR_NONE) {
          const Expression *item = expression_at(context, child);
          if (item == NULL || !write_byte(context, ' ')) return false;
          if (item->kind == EXPR_NAME) {
            const ExpressionAllocation *text = expression_text(context, item);
            if (context->remaining == 0 || text == NULL)
              return render_fail(context, "Invalid expression tree");
            context->remaining--;
            if (!write_text(context, text->data)) return false;
          } else if (!render_expression(context, child, depth, false)) return false;
          child = item->next;
        }
        return true;
      }
      if (!write_text(context, " {")) return false;
    } else if (!write_text(context, "expr {")) return false;
    while (child != EXPR_NONE) {
      const Expression *item = expression_at(context, child);
      if (item == NULL || !line(context, depth + 1u)) return false;
      if (!render_expression(context, child, depth + 1u, false)) return false;
      child = item->next;
    }
    return line(context, depth) && write_byte(context, '}');
  }

  bool compact = compact_list(context, child, depth);
  if (!write_byte(context, '(')) return false;
  bool first = true;
  while (child != EXPR_NONE) {
    const Expression *item = expression_at(context, child);
    if (item == NULL) return false;
    if (!first) {
      if (compact) {
        if (!write_byte(context, ' ')) return false;
      } else if (!line(context, depth + 1u)) return false;
    }
    if (!render_expression(context, child, depth + 1u, first)) return false;
    first = false;
    child = item->next;
  }
  return write_byte(context, ')');
}

static bool render_expression(
  RenderContext *context,
  uint32_t index,
  uint32_t depth,
  bool head
) {
  // Parsed trees cannot contain cycles or exceed the parser’s nesting limit.
  // Validate these assumptions for host-constructed expression tables too.
  if (context->remaining == 0 || depth > PARSER_MAX_DEPTH)
    return render_fail(context, "Invalid expression tree depth or cycle");
  context->remaining--;
  const Expression *expression = expression_at(context, index);
  if (expression == NULL) return false;
  switch (expression->kind) {
    case EXPR_LIST:
      return render_list(context, expression, depth);
    case EXPR_NAME:
    case EXPR_STRING: {
      const ExpressionAllocation *text = expression_text(context, expression);
      if (text == NULL) return false;
      if (expression->kind == EXPR_NAME)
        return render_name(context, text->data, text->length, depth, head);
      return render_string(context, text->data, text->length, depth);
    }
    case EXPR_U32:
    case EXPR_I32:
    case EXPR_F32:
      return render_number(context, expression->kind, expression->data, depth);
    default:
      return render_fail(context, "Expression kind has no source representation");
  }
}

// Keep short instruction declarations on one line. Any operand needing a
// reconstruction comment uses a multiline declaration instead.
static bool compact_instruction(const ProgramInstruction *instruction) {
  size_t width = 16u; // Account for the instruction keyword, quotes and delimiters.
  size_t length = strlen(instruction->name);
  if (length > 64u) return false;
  width += length;
  for (size_t i = 0; i < length; ++i) {
    unsigned char c = (unsigned char)instruction->name[i];
    if (c < 32u || c >= 127u || c == '"' || c == '\\') return false;
  }
  size_t remaining = instruction->argc;
  for (const ProgramMetadataArg *arg = instruction->args; arg != NULL; arg = arg->next) {
    if (remaining == 0) return false;
    remaining--;
    switch (arg->value.type) {
      case TYPE_U32:
        width += 12u; // A u32 needs at most ten digits and a separator.
        break;
      case TYPE_I32:
        if (arg->value.as.i32 >= 0) return false;
        width += 12u; // Include the minus sign and separator.
        break;
      case TYPE_F32: {
        uint32_t bits = 0;
        memcpy(&bits, &arg->value.as.f32, sizeof(bits));
        if (f32_requires_reconstruction(bits)) return false;
        width += 16u;
        break;
      }
      case TYPE_STRING: {
        String string = arg->value.as.string;
        if (string.length > 64u || (string.length != 0 && string.data == NULL)) return false;
        for (size_t i = 0; i < string.length; ++i) {
          unsigned char c = (unsigned char)string.data[i];
          if (c < 32u || c >= 127u || c == '"' || c == '\\') return false;
        }
        width += string.length + 3u; // Quotes and a separator.
        break;
      }
      default: return false;
    }
    if (width > 80u) return false;
  }
  return remaining == 0 && width <= 80u;
}

static bool render_instruction_arg(RenderContext *context, const Value *value) {
  uint32_t bits = 0;
  switch (value->type) {
    case TYPE_STRING:
      return render_string(context, value->as.string.data, value->as.string.length, 1u);
    case TYPE_U32:
      return render_number(context, EXPR_U32, value->as.u32, 1u);
    case TYPE_I32:
      memcpy(&bits, &value->as.i32, sizeof(bits));
      return render_number(context, EXPR_I32, bits, 1u);
    case TYPE_F32:
      memcpy(&bits, &value->as.f32, sizeof(bits));
      return render_number(context, EXPR_F32, bits, 1u);
    default:
      return render_fail(context, "Unsupported instruction argument type");
  }
}

bool render_expressions(
  const Interpreter *interpreter,
  const ProgramMetadata *metadata,
  ExpressionRenderer renderer,
  FILE *stream,
  char (*error)[ERR_MSG_SIZE]
) {
  RenderContext context = {
    .interpreter = interpreter,
    .stream = stream,
    .error = error,
    .confetti = renderer == EXPRESSION_RENDER_CONFETTI,
  };
  if (error != NULL) (*error)[0] = '\0';
  if (
    interpreter == NULL || !interpreter->configured || stream == NULL ||
    (renderer != EXPRESSION_RENDER_LISPICO && renderer != EXPRESSION_RENDER_CONFETTI) ||
    interpreter->expression_count > interpreter->storage.expression_capacity ||
    interpreter->storage.expressions == NULL ||
    interpreter->expression_allocation_count
      > interpreter->storage.expression_allocation_capacity ||
    interpreter->storage.expression_allocations == NULL
  ) return render_fail(&context, "Invalid expression rendering arguments");
  context.remaining = interpreter->expression_count;

  // Preserve all collected instructions, including duplicates and include-once.
  if (metadata != NULL) {
    context.restricted = true;
    size_t remaining = metadata->instructions_count;
    for (const ProgramInstruction *item = metadata->instructions; item != NULL; item = item->next) {
      if (remaining == 0 || item->name == NULL)
        return render_fail(&context, "Invalid instruction metadata");
      remaining--;
      bool compact = compact_instruction(item);
      const char *opening =
        context.confetti
          ? (compact ? "instruction" : "instruction {")
          : "(instruction";
      if (!write_text(&context, opening)) return false;
      if (context.confetti && !compact) {
        if (!line(&context, 1u)) return false;
      } else if (!write_byte(&context, ' ')) return false;
      if (!render_string(&context, item->name, strlen(item->name), 1u)) return false;
      size_t arguments = item->argc;
      for (const ProgramMetadataArg *arg = item->args; arg != NULL; arg = arg->next) {
        if (arguments == 0) return render_fail(&context, "Invalid instruction arguments");
        arguments--;
        if (compact) {
          if (!write_byte(&context, ' ')) return false;
        } else if (!line(&context, 1u)) return false;
        if (!render_instruction_arg(&context, &arg->value)) return false;
      }
      if (arguments != 0) return render_fail(&context, "Missing instruction arguments");
      if (context.confetti) {
        if (!compact && (!line(&context, 0u) || !write_byte(&context, '}'))) return false;
        if (!write_byte(&context, '\n')) return false;
      } else if (!write_text(&context, ")\n")) return false;
    }
    if (remaining != 0) return render_fail(&context, "Missing instruction metadata");
    if (metadata->instructions != NULL && interpreter->expression_count != 0) {
      if (!write_byte(&context, '\n')) return false;
    }
  }

  context.restricted = false;

  // Index zero is the first surviving top-level expression of a nonempty parse.
  uint32_t index = interpreter->expression_count == 0 ? EXPR_NONE : 0u;
  while (index != EXPR_NONE) {
    const Expression *expression = expression_at(&context, index);
    if (expression == NULL) return false;
    if (!render_expression(&context, index, 0u, false) || !write_byte(&context, '\n')) return false;
    index = expression->next;
  }
  if (context.remaining != 0) return render_fail(&context, "Unreachable expression table entries");
  if (fflush(stream) == EOF || ferror(stream))
    return render_fail(&context, "Unable to flush rendered expressions");
  return !context.failed;
}
