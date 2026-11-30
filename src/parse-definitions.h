#pragma once

// Presence-only compile-time definitions. Names are borrowed from the host;
// the parser never modifies or frees these nodes or their names.
typedef struct ParseTimeDefinition {
  const char *name;
  struct ParseTimeDefinition *next;
} ParseTimeDefinition;
