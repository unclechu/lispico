#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "expression.h"
#include "parse-definitions.h"
#include "program-metadata.h"
#include "source-registry.h"

// Parse source into the global `expressions` and `expression_allocations` tables.
// Clears previous expressions first; leaves both tables empty on failure.
bool parse_source(
  Interpreter *interpreter,
  const char *source,
  size_t length,
  char (*error)[ERR_MSG_SIZE]
);

// Parse with recursive, static `(include "PATH")` expansion. Paths are resolved
// relative to the containing file; a `NULL` or `/dev/stdin` main path uses cwd.
// When the expression source map is enabled, registry must contain the main
// source as entry 0, and included source buffers are retained in the registry
// until `clean_source_registry()`. With source mapping disabled, registry may
// be `NULL` and included buffers are discarded as soon as they are parsed.
bool parse_source_with_includes(
  Interpreter *interpreter,
  const char *source,
  size_t length,
  const char *source_path,
  SourceRegistry *registry,
  char (*error)[ERR_MSG_SIZE]
);

// Structured parsing failure data for source excerpts and include traces.
// `location` refers to the failing source occurrence when available. The
// include trace is formatted while recursive parser frames are still alive,
// so it works even when source mapping and source retention are disabled.
typedef struct {
  bool has_location;
  ExpressionSourceLocation location;
  char path[ERR_MSG_SIZE]; // Snapshot, valid even after unmapped includes are freed.
  char include_trace[ERR_MSG_SIZE];
  bool include_trace_truncated; // Further outer include sites did not fit.
  char macro_trace[ERR_MSG_SIZE];
  bool macro_trace_truncated; // Further outer macro expansion sites did not fit.
} ParseDiagnostic;

// Like `parse_source_with_includes()`, but additionally capture a structured
// failure location and the include chain. The source registry is still optional
// when source maps are disabled.
bool parse_source_with_includes_diagnostic(
  Interpreter *interpreter,
  const char *source,
  size_t length,
  const char *source_path,
  SourceRegistry *registry,
  char (*error)[ERR_MSG_SIZE],
  ParseDiagnostic *diagnostic
);

// Like `parse_source()`, but also return parse-time (instruction) declarations.
// The caller owns `metadata` and releases it with `free_program_metadata()`.
// It must be zero-initialized before first use. Re-parsing clears its old
// contents; parsing failure leaves both metadata and expressions empty.
// Passing NULL discards collected instructions, while still removing them
// from the parsed expression tree.
bool parse_source_with_metadata(
  Interpreter *interpreter,
  const char *source,
  size_t length,
  ProgramMetadata *metadata,
  char (*error)[ERR_MSG_SIZE]
);

// Like `parse_source_with_includes_diagnostic()`, with optional instruction
// metadata output. Instructions from included files are collected in encounter
// order. Source locations are retained only if the expression map is enabled;
// `source_id` refers to the same `SourceRegistry` used for expression locations.
bool parse_source_with_includes_diagnostic_metadata(
  Interpreter *interpreter,
  const char *source,
  size_t length,
  const char *source_path,
  SourceRegistry *registry,
  ProgramMetadata *metadata,
  char (*error)[ERR_MSG_SIZE],
  ParseDiagnostic *diagnostic
);

// Like `parse_source_with_metadata()`, but resolve compile-time conditions
// against the host-supplied definitions and preceding source `define` and `undefine` operations.
// NULL means no initial host definitions. The host list remains borrowed and unchanged;
// source definition overrides are parse-local and shared across all includes.
bool parse_source_with_definitions(
  Interpreter *interpreter,
  const char *source,
  size_t length,
  const ParseTimeDefinition *definitions,
  ProgramMetadata *metadata,
  char (*error)[ERR_MSG_SIZE]
);

// The full include-aware entry point with compile-time definitions.
// Existing parser APIs begin with an empty host definition set.
bool parse_source_with_includes_diagnostic_metadata_definitions(
  Interpreter *interpreter,
  const char *source,
  size_t length,
  const char *source_path,
  SourceRegistry *registry,
  const ParseTimeDefinition *definitions,
  ProgramMetadata *metadata,
  char (*error)[ERR_MSG_SIZE],
  ParseDiagnostic *diagnostic
);
