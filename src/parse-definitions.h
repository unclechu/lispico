#pragma once

// Host-supplied presence-only compile-time definitions, e.g. CLI `-DDEBUG`.
// The parser never modifies or frees these nodes or their names. Source flag
// overrides are stored separately and released at the end of each parse.
typedef struct ParseTimeDefinition {
  const char *name;
  struct ParseTimeDefinition *next;
} ParseTimeDefinition;
