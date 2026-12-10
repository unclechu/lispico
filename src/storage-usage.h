#pragma once

#include <stdio.h>
#include <stdbool.h>
#include <stddef.h>

#include "storage.h"
#include "source-registry.h"
#include "program-metadata.h"

// Print a snapshot of retained interpreter storage, not peak or process memory.
// The main source buffer is host-owned; its actual size is supplied separately.
// Pass false for `with_runtime` when rendering without evaluation. This helper
// does not allocate interpreter storage or modify the interpreter or metadata.
void print_interpreter_storage_usage(
  FILE *stream,
  const Interpreter *interpreter,
  const SourceRegistry *registry,
  const ProgramMetadata *metadata,
  size_t source_length,
  size_t source_capacity,
  bool with_runtime
);
