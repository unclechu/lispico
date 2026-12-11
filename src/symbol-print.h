#pragma once

#include "memory-operations.h"

#include <stdio.h>

#include "symbol.h"

const char* show_SymbolKind(SymbolKind kind);
const char* show_ValueType(ValueType type);

// WARNING! Caller must free the allocated resulting string!
char* show_String(String string);

// WARNING! Caller must free the allocated resulting string!
char* show_Value(Value value);

// WARNING! Caller must free the allocated resulting string!
char* show_Array(Array array);

// Borrow a standalone string’s textual prefix, retaining its backing storage.
bool string_text_view(String source, String *result);

// These destinations use the same untyped value representation.
// The caller of `write_stringified_datum` supplies exactly `length` bytes;
// no terminator is appended. None of these helpers allocates content memory.
bool measure_stringified_datum(Datum datum, size_t *length);
bool write_stringified_datum(Datum datum, char *data, size_t length);
// Write up to `capacity` bytes and return the actual prefix length.
// Truncation is successful; an invalid representation is not.
bool write_stringified_datum_prefix(
  Datum datum,
  char *data,
  size_t capacity,
  size_t *written
);
bool print_stringified_datum(Datum datum, FILE *stream);

char* show_String_with_memory(const MemoryState *memory, String string);

char* show_Value_with_memory(const MemoryState *memory, Value value);

char* show_Array_with_memory(const MemoryState *memory, Array array);

bool measure_stringified_datum_with_memory(const MemoryState *memory, Datum datum, size_t *length);

bool write_stringified_datum_with_memory(
  const MemoryState *memory,
  Datum datum,
  char *data,
  size_t length
);

bool write_stringified_datum_prefix_with_memory(
  const MemoryState *memory,
  Datum datum,
  char *data,
  size_t capacity,
  size_t *written
);

bool print_stringified_datum_with_memory(const MemoryState *memory, Datum datum, FILE *stream);
