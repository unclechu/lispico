// Presence-only compile-time flags shared by both parser frontends.
#pragma once

#include "parse-fragment-definitions.h"

#include <stdlib.h>
#include <string.h>

#ifdef PARSE_IMPLEMENTATION
#  define PARSE_PRIVATE static
#else
#  define PARSE_PRIVATE extern
#endif

PARSE_PRIVATE bool parser_fail(Parser *parser, const char *message);

#undef PARSE_PRIVATE

// Consult the union of borrowed `-D` flags and preceding `(define "NAME")`
// operations. An included file or a macro can add flags to this same set.
static bool flag_is_defined(const Parser *parser, const char *name) {
  const ParseTimeDefinitionContext *context = parser->definitions;
  for (
    const SourceDefinition *flag = context->source;
    flag != NULL;
    flag = flag->next
  ) {
    if (strcmp(flag->name, name) == 0) return true;
  }
  for (
    const ParseTimeDefinition *flag = context->host;
    flag != NULL;
    flag = flag->next
  ) {
    if (flag->name != NULL && strcmp(flag->name, name) == 0) return true;
  }
  return false;
}

// `(define "DEBUG")` is idempotent and contributes no runtime expression,
// allocation entry or metadata. Match the CLI's presence-only name restrictions.
static bool define_parse_time_flag(Parser *parser, const char *name, size_t length) {
  if (length == 0 || strlen(name) != length)
    return parser_fail(parser, "Compile-time flag name must be nonempty and contain no null bytes");
  if (name[0] == '-')
    return parser_fail(parser, "Compile-time flag name cannot start with a dash");
  if (strchr(name, '=') != NULL)
    return parser_fail(parser, "Compile-time flags do not accept values");
  if (flag_is_defined(parser, name)) return true;

  if (length > (SIZE_MAX - sizeof(SourceDefinition) - 1u)) // -1 to exclude `\0`
    return parser_fail(parser, "Compile-time flag name exceeds allocation limit");
  SourceDefinition *flag = malloc(sizeof(*flag) + length + 1u); // +1 for `\0`
  if (flag == NULL) return parser_fail(parser, "Unable to allocate compile-time definition");
  memcpy(flag->name, name, length + 1u); // +1 to include `\0`
  flag->next = parser->definitions->source;
  parser->definitions->source = flag;
  return true;
}

// Release only parser-owned definitions on either success or failure.
// A second parse starts with its own empty source-defined flag set.
static void free_source_definitions(ParseTimeDefinitionContext *context) {
  while (context->source != NULL) {
    SourceDefinition *flag = context->source;
    context->source = flag->next;
    wipe_memory(flag, sizeof(*flag) + strlen(flag->name) + 1u); // +1 to include `\0`
    free(flag);
  }
}

// A hack to suppress warnings about unused `static`s.
#ifndef PARSE_IMPLEMENTATION
typeof(&define_parse_time_flag) define_parse_time_flag_ref = &define_parse_time_flag;
typeof(&free_source_definitions) free_source_definitions_ref = &free_source_definitions;
#endif
