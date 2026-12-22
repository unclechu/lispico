#pragma once

#include <stdio.h>

#include "byte-order.h"
#include "memory-operations.h"
#include "symbol.h"

// Validate all content before opening a file or writing to a stream.
// `first_argument` is the one-based index of `args[0]` in the original call.
bool validate_output_bytes(
  const Datum *args,
  size_t argc,
  const char *fn_name,
  size_t first_argument,
  char (*fail_msg)[ERR_MSG_SIZE]
);

// Write the validated arguments in order. Pass `host_endianness()` for native output.
// The caller owns stream locking, any trailing newline, flushing and closing.
bool write_output_bytes(
  const MemoryState *memory,
  FILE *stream,
  const Datum *args,
  size_t argc,
  ByteOrder order
);
