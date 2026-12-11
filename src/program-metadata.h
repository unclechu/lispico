#pragma once

#include "memory-operations.h"

#include <stdbool.h>
#include <stddef.h>

#include "expression.h"

// A literal instruction argument, linked in encounter order.
//
// Supported values have type `TYPE_STRING`, `TYPE_U32`, `TYPE_I32`, or `TYPE_F32`.
// String bytes (allocated memory) belong to `ProgramMetadata`.
typedef struct ProgramMetadataArg {
  Value value;
  struct ProgramMetadataArg *next;
} ProgramMetadataArg;

typedef struct ProgramInstruction {
  char *name;
  ProgramMetadataArg *args;
  ProgramMetadataArg *args_tail;
  size_t argc;

  // Source mapping is optional. When available, `source_id` identifies the
  // containing source occurrence in the host’s `SourceRegistry`, including
  // the include chain through that registry.
  bool has_source_location;
  ExpressionSourceLocation source_location;

  struct ProgramInstruction *next;
} ProgramInstruction;

typedef struct {
  MemoryState memory;
  ProgramInstruction *instructions;
  ProgramInstruction *instructions_tail;
  size_t instructions_count;
} ProgramMetadata;

// Free all linked instructions, their argument nodes, and string storage.
// This does not touch expressions, the symbol table, or runtime allocations.
// The metadata must be zero-initialized before first use. Safe to repeat.
void free_program_metadata(ProgramMetadata *metadata);
