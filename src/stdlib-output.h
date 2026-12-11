#pragma once

#include "memory-operations.h"

#include <stdio.h>

#include "symbol.h"

// Content interpretation is independent of the output destination.
typedef enum {
  OUTPUT_STRING,
  OUTPUT_CHARS,
  OUTPUT_POLY,
} OutputContentKind;

// Shared preflight for the new output variants. The strict string variants
// retain their existing function-specific diagnostics.
bool validate_output_content(
  Datum datum,
  OutputContentKind kind,
  const char *fn_name,
  size_t argument_index,
  char (*fail_msg)[ERR_MSG_SIZE]
);

// Write previously validated content without allocating a temporary string.
bool write_output_content(FILE *stream, Datum datum, OutputContentKind kind);

bool validate_output_content_with_memory(
  const MemoryState *memory,
  Datum datum,
  OutputContentKind kind,
  const char *fn_name,
  size_t argument_index,
  char (*fail_msg)[ERR_MSG_SIZE]
);

bool write_output_content_with_memory(
  const MemoryState *memory,
  FILE *stream,
  Datum datum,
  OutputContentKind kind
);
