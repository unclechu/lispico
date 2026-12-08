#pragma once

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
