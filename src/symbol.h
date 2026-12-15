#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

#include "constants.h"

// A discriminator for the `Symbol` type
typedef enum {
  SYM_EMPTY = 0,
  SYM_VARIABLE,
  SYM_ARRAY,
  SYM_LABEL,
  SYM_NATIVE_FUNCTION,
} SymbolKind;

// Allowed data types for a value
typedef enum {
  TYPE_VOID = 0,
  TYPE_U32,
  TYPE_I32,
  TYPE_F32,
  TYPE_STRING,
} ValueType;

// A byte string with optional read-only view metadata.
//
// `data` points to the first visible byte, while `base` identifies the
// beginning of its backing storage. Ordinary strings have `base == data`;
// read-only views may point inside their original allocation.
//
// `immutable_ref` restricts writes through this view, not through other
// references to the same backing storage. An immutable reference is a
// read-only view, not immutable underlying memory.
//
// `nul_terminated` indicates that `data[length]` is known to contain '\0'.
// Strings currently retain this guarantee whenever `data` is non-NULL;
// future read-only slices may not. Embedded NUL bytes remain valid.
// The termination flag is meaningful only when `data` is non-NULL.
// A zero-initialized `String` represents an empty string with no buffer.
typedef struct {
  const char *data;

  // Backing allocation start, used by GC even when `data` is an interior
  // view. Non-runtime-owned buffers are not freed by GC.
  const char *base;

  size_t length;

  bool immutable_ref;
  bool nul_terminated;

  // Only stable parsed text and symbol names may carry a trusted hash.
  // Read-only views of writable runtime buffers must not acquire one.
  bool hash_valid;
  bool has_expression_allocation;
  uint32_t name_hash;
  uint32_t name_allocation_index;
} String;

// A value of a specific type
typedef struct {
  ValueType type;
  union {
    uint32_t u32; // `TYPE_U32` type
    int32_t i32; // `TYPE_I32` type
    float f32; // `TYPE_F32` type
    String string; // String `TYPE_STRING` type
  } as;
} Value;

typedef struct {
  ValueType element_type;
  uint32_t length;
  void *data; // Raw C elements; string arrays contain `String` descriptors.
  void *base; // Backing allocation start, used by GC for interior views.
  bool immutable_ref; // Read-only array view, independent of string elements.
} Array;

// A higher-level value (combining `Value` and `Array`).
//
// Note that `Array` can’t be part of `Value` because an `Array` contains
// `Value`s but there is no support for arrays for more than one dimension. So
// `Value` can’t contain `Array`s.
typedef struct {
  SymbolKind kind; // Only one of these: SYM_EMPTY, SYM_VARIABLE, SYM_ARRAY, SYM_LABEL
  union {
    Value value; // `kind == SYM_VARIABLE`
    Array array; // `kind == SYM_ARRAY`
    uint32_t instruction_index; // `kind == SYM_LABEL`
  } as;
} Datum;

// Forward declaration to avoid circular header dependencies.
typedef struct Interpreter Interpreter;

// A native C-function pointer to be stored in a `Symbol`.
// Allowing you to make wrapper functions compatible with the interpreted
// language that would execute arbitrary C-code (e.g. FFI bindings for IO).
typedef Datum (*NativeFunction)(Interpreter *interpreter, const Datum *args, size_t argc);

typedef struct Symbol {
  char name[SYMBOL_NAME_SIZE];
  uint32_t name_hash; // Full FNV-1a hash, independent of symbol table capacity.
  SymbolKind kind;

  // Once frozen, neither the symbol nor the storage it owns may be modified
  // during this evaluation. A new evaluation starts with a clean symbol table.
  bool frozen;

  // Local symbols remain identifiable after their scope has been cleaned up.
  // Their names may still occupy entries in the global symbol table.
  bool defined_as_local;

  // Active `(do)` activation that owns this local symbol, if any.
  // These links do not affect the global symbol table or its probing.
  //
  // After leaving `(do)` scope the local variable is fully reset to
  // `TYPE_VOID`. And these pointers are also reset to `NULL`. So after cleanup
  // happens the `(do)` scope does not own them anymore, but the `TYPE_VOID`
  // symbols stay in the symbols table (there are no deletions). Next `(do)`
  // evaluation would just re-use/override them by another `(local)`/`(local-*)`
  // call.
  struct EvalLocalScopeFrame *local_scope_owner;
  struct Symbol *next_local;

  union {
    // `kind == SYM_VARIABLE`
    Value variable;

    // `kind == SYM_ARRAY`
    Array array;

    // `kind == SYM_LABEL`
    // Index of the instruction to execute when jumping to this label.
    uint32_t instruction_index;

    // `kind == SYM_NATIVE_FUNCTION`
    // A native C function stored. So that arbitrary C-functions can extend
    // the `symbols` table.
    NativeFunction native_function;
  } as;
} Symbol;

uint32_t symbol_name_hash(const char *name);
// Internal fast path; the supplied hash must correspond to the entire name.
Symbol* symbol_lookup_hashed(Interpreter *interpreter, const char *name, uint32_t name_hash);

// The name must already be validated and NUL-terminated. Metadata, when
// supplied, describes the original unchanged bytes before qualification.
Symbol* symbol_lookup_cached(
  Interpreter *interpreter,
  const char *name,
  const String *metadata,
  uint32_t scope_expression_index,
  bool function_label
);
Symbol* symbol_lookup_scoped_cached(
  Interpreter *interpreter,
  const char *name,
  const String *metadata
);
Symbol* symbol_lookup_introspection_cached(
  Interpreter *interpreter,
  const char *name,
  const String *metadata
);

// Metadata for an exact, immutable parsed text allocation. Call only for
// `EXPR_NAME` or `EXPR_STRING`; array allocations are not text.
String expression_name_string(const Interpreter *interpreter, uint32_t allocation_index);

// Prepare optional program-sized hashes after parsing, while quiescent.
// The first variant owns its buffer; the second borrows host storage until
// expression cleanup. Do not edit the parsed tables while caches are in use.
// A failed preparation leaves the previous cache unchanged. A zero hash
// is treated as uncached and falls back to ordinary hashing.
bool prepare_symbol_hash_cache(Interpreter *interpreter);
bool prepare_symbol_hash_cache_with_storage(
  Interpreter *interpreter,
  uint32_t *hashes,
  uint32_t capacity
);
void clean_symbol_hash_cache(Interpreter *interpreter);
void clean_symbol_index_cache(Interpreter *interpreter);

Symbol* symbol_lookup(Interpreter *interpreter, const char *name);
Symbol* symbol_lookup_scoped(Interpreter *interpreter, const char *name);
Symbol* symbol_lookup_introspection(Interpreter *interpreter, const char *name);
bool local_symbol_name(
  uint32_t expression_index,
  const char *name,
  char (*result)[SYMBOL_NAME_SIZE]
);
void register_local_symbol(Interpreter *interpreter, Symbol *symbol);
Symbol* symbol_define(Interpreter *interpreter, const char *name, SymbolKind kind);
void clean_symbols(Interpreter *interpreter);

// Error outcomes for the `symbol_define` function.
typedef enum {
  INCORRECT_INPUT = 0,
  ALREADY_DEFINED,
  TABLE_IS_FULL,
} symbol_define_error_t;
