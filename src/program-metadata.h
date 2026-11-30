#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "expression.h"

// A literal instruction argument.
//
// Supported values have type `TYPE_STRING`, `TYPE_U32`, `TYPE_I32`, or `TYPE_F32`.
//
// String bytes (allocated memory) belong to `ProgramMetadata`.
typedef struct {
  Value value;
} ProgramMetadataArg;

typedef struct {
  char *name;
  ProgramMetadataArg *args;
  size_t argc;

  // Source mapping is optional. When available, `source_id` identifies the
  // containing source occurrence in the host’s `SourceRegistry`, including
  // the include chain through that registry.
  bool has_source_location;
  ExpressionSourceLocation source_location;
} ProgramInstruction;

typedef struct {
  ProgramInstruction *instructions;
  size_t instructions_count;
} ProgramMetadata;

// Free all instruction names, argument storage, and the instruction array.
// This does not touch expressions, the symbol table, or runtime allocations.
// The metadata must be zero-initialized before first use. Safe to repeat.
void free_program_metadata(ProgramMetadata *metadata);
