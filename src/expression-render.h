#pragma once

#include "memory-operations.h"

#include <stdio.h>
#include "program-metadata.h"

typedef enum {
  EXPRESSION_RENDER_LISPICO,
  EXPRESSION_RENDER_CONFETTI,
} ExpressionRenderer;

// Render parsed expressions and instructions without touching runtime state.
// The stream belongs to the caller. A failed write may leave partial output.
// NaN payloads are reconstructed on a best-effort basis.
bool render_expressions(
  const Interpreter *interpreter,
  const ProgramMetadata *metadata,
  ExpressionRenderer renderer,
  FILE *stream,
  char (*error)[ERR_MSG_SIZE]
);

// Render one borrowed parse-time AST fragment (a sequence may contain several
// expressions). The caller owns the exact-sized NUL-terminated result and must
// wipe and free it. The length excludes the NUL; failure leaves outputs intact.
struct MacroNode;
bool render_macro_syntax(
  const struct MacroNode *node,
  ExpressionRenderer renderer,
  char **text,
  size_t *length,
  char (*error)[ERR_MSG_SIZE]
);

bool render_macro_syntax_with_memory(
  const MemoryState *memory,
  const struct MacroNode *node,
  ExpressionRenderer renderer,
  char **text,
  size_t *length,
  char (*error)[ERR_MSG_SIZE]
);

// Diagnostic rendering retains structural sequence wrappers at every depth.
// The ordinary syntax-rendering entry points retain their flattening behavior.
bool render_macro_syntax_with_options(
  const MemoryState *memory,
  const struct MacroNode *node,
  ExpressionRenderer renderer,
  bool preserve_sequences,
  char **text,
  size_t *length,
  char (*error)[ERR_MSG_SIZE]
);
