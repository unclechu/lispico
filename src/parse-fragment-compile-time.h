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

// Host flags are borrowed and must remain unchanged, even if source code
// removes one of them with `(undefine "DEBUG")`.
static bool host_flag_is_defined(const ParseTimeDefinitionContext *context, const char *name) {
  for (
    const ParseTimeDefinition *flag = context->host;
    flag != NULL;
    flag = flag->next
  ) {
    if (flag->name != NULL && strcmp(flag->name, name) == 0) return true;
  }
  return false;
}

// Source overrides take precedence over the initial host definitions.
static bool flag_is_defined(const Parser *parser, const char *name) {
  const ParseTimeDefinitionContext *context = parser->definitions;
  for (
    const SourceDefinition *flag = context->source;
    flag != NULL;
    flag = flag->next
  ) {
    if (strcmp(flag->name, name) == 0) return flag->defined;
  }
  return host_flag_is_defined(context, name);
}

static void free_source_definition(SourceDefinition *flag) {
  // +1 includes the terminating `\0` of the inline name.
  wipe_memory(flag, sizeof(*flag) + strlen(flag->name) + 1u);
  free(flag);
}

// Both `(define "NAME")` and `(undefine "NAME")` are idempotent and
// contribute no runtime expressions, allocation entries or metadata.
static bool set_parse_time_flag(
  Parser *parser,
  const char *name,
  size_t length,
  bool defined
) {
  if (length == 0 || strlen(name) != length)
    return parser_fail(parser, "Compile-time flag name must be nonempty and contain no null bytes");
  if (name[0] == '-')
    return parser_fail(parser, "Compile-time flag name cannot start with a dash");
  if (strchr(name, '=') != NULL)
    return parser_fail(parser, "Compile-time flags do not accept values");

  // Find the link to the current override, if any, so it can be unlinked
  // without a separate traversal of the list.
  ParseTimeDefinitionContext *context = parser->definitions;
  SourceDefinition **link = &context->source;
  while (*link != NULL && strcmp((*link)->name, name) != 0)
    link = &(*link)->next;

  // Store only differences from the initial host set. For example,
  // undefining a host flag records its absence; defining it again removes
  // that override. Undefining a source-only flag releases its allocation.
  bool host_defined = host_flag_is_defined(context, name);
  if (defined == host_defined) {
    if (*link != NULL) {
      SourceDefinition *flag = *link;
      *link = flag->next;
      free_source_definition(flag);
    }
    return true;
  }

  // The requested override is already present.
  if (*link != NULL) return true;

  // -1 reserves space for the terminating `\0` of the inline name.
  if (length > (SIZE_MAX - sizeof(SourceDefinition) - 1u))
    return parser_fail(parser, "Compile-time flag name exceeds allocation limit");
  SourceDefinition *flag = malloc(sizeof(*flag) + length + 1u); // +1 for `\0`
  if (flag == NULL) return parser_fail(parser, "Unable to allocate compile-time definition");
  memcpy(flag->name, name, length + 1u); // +1 to include `\0`
  flag->defined = defined;
  flag->next = context->source;
  context->source = flag;
  return true;
}

// Release parser-owned overrides on either success or failure. A second parse
// starts with the original host flags and no source overrides.
static void free_source_definitions(ParseTimeDefinitionContext *context) {
  while (context->source != NULL) {
    SourceDefinition *flag = context->source;
    context->source = flag->next;
    free_source_definition(flag);
  }
}

// A hack to suppress warnings about unused `static`s.
#ifndef PARSE_IMPLEMENTATION
typeof(&set_parse_time_flag) set_parse_time_flag_ref = &set_parse_time_flag;
typeof(&free_source_definitions) free_source_definitions_ref = &free_source_definitions;
typeof(&flag_is_defined) flag_is_defined_ref = &flag_is_defined;
#endif
