#pragma once

#include "expression.h"

// A restricted parse-time literal. Numeric data uses the same bit representation
// as `Expression.data`; optional numeric text preserves the original spelling.
// All supplied text must be NUL-terminated, with length excluding that NUL.
// Name values must be nonempty symbol keys without embedded NUL bytes.
// Kind zero denotes the default flag value `u32:1` for legacy host initializers.
typedef struct {
  ExpressionKind kind;
  uint32_t data;
  const char *text;
  size_t text_length;
} ParseTimeValue;

// Host-supplied compile-time definitions, e.g. CLI `-DDEBUG` or `-Dlimit=u32:42`.
// The parser borrows the nodes, names and value text without modifying them.
// Source overrides are stored separately and released at the end of each parse.
typedef struct ParseTimeDefinition {
  const char *name;
  struct ParseTimeDefinition *next;
  ParseTimeValue value;
} ParseTimeDefinition;
