#pragma once

#define _POSIX_C_SOURCE 200809L

#include <sys/stat.h>

#include "parse.h"
#include "number.h"
#include "storage.h"
#include "wipe-memory.h"

// File identities that declared (instruction "include-once") during this parse.
// This list is independent of the source registry and active include frames.
typedef struct IncludeOnceEntry {
  dev_t device;
  ino_t inode;
  struct IncludeOnceEntry *next;
} IncludeOnceEntry;

typedef struct IncludeFrame {
  dev_t device;
  ino_t inode;
  const struct IncludeFrame *previous;
} IncludeFrame;

typedef struct {
  SourceRegistry *registry;
  const IncludeFrame *active;
} IncludeContext;

// Raw macro syntax is held outside the runtime expression table. Nodes contain
// complete expressions, so substitutions never modify string fragments.
typedef struct MacroNode {
  uint32_t kind;
  uint32_t data;
  char *text;
  size_t text_length;
  ExpressionSourceLocation location;
  struct MacroNode *first_child;
  struct MacroNode *next;
} MacroNode;

typedef struct MacroParameter {
  char *name;
  struct MacroParameter *next;
} MacroParameter;

typedef struct MacroDefinition {
  char *name;
  MacroParameter *parameters;
  MacroNode *body;
  size_t parameter_count;
  ExpressionSourceLocation location;
  struct MacroDefinition *next;
} MacroDefinition;

typedef struct {
  MacroDefinition *first;
  MacroDefinition *last;
} MacroContext;

typedef struct MacroBinding {
  const char *name;
  const MacroNode *value;
  const struct MacroBinding *value_bindings;
  struct MacroBinding *next;
} MacroBinding;

typedef struct MacroExpansionFrame {
  const MacroDefinition *macro;
  const struct MacroExpansionFrame *previous;
  const MacroExpansionTrace *trace;
} MacroExpansionFrame;

typedef struct {
  Interpreter *interpreter;

  // Input text
  const char *source;
  size_t length;
  const char *path;
  bool is_included;
  uint32_t source_id;
  IncludeContext *includes; // `NULL` for the original single-source parser API.
  ProgramMetadata *metadata; // Owned by the current parse operation.
  MacroContext *macros; // Shared across includes and selected conditions.
  const MacroExpansionFrame *active_macro; // Parent when parsing macro-generated includes.
  const ParseTimeDefinition *definitions; // Host-owned compile-time flags.
  uint32_t conditional_depth; // Conditions do not introduce runtime scopes.
  IncludeOnceEntry **include_once_entries; // Shared across the entire parse operation.
  uint32_t file_base_depth; // Depth at which this file was included.
  bool has_source_expressions; // Instructions do not count as source expressions.

  // Parsing character position relative to the input
  size_t position;
  // Current line of the input where the parser is currently looking at
  size_t line;
  // Current column of the line of the input where the parser is currently looking at
  size_t column;

  // S-expression current depth
  uint32_t depth;

  // Error message pointer to report error message to
  char (*error)[ERR_MSG_SIZE];
  ParseDiagnostic *diagnostic; // Optional, for the host’s error renderer.
} Parser;

// A sequence of sibling expressions. An empty range has both indices set to
// EXPR_NONE. Includes return zero or more expressions here.
typedef struct {
  uint32_t first;
  uint32_t last;
} ParsedExpressions;
