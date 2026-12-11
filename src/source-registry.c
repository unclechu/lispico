#include <inttypes.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "constants.h"
#include "source-registry.h"
#include "wipe-memory.h"

bool register_source_file(
  SourceRegistry *registry,
  const char *path,
  const char *source,
  size_t length,
  uint32_t *source_id
) {
  if (
    registry == NULL ||
    path == NULL ||
    (source == NULL && length != 0) ||
    source_id == NULL ||
    registry->count >= UINT32_MAX
  ) return false;

  if (registry->count >= registry->capacity) {
    if (!registry->dynamic) return false;

    uint32_t capacity =
      registry->capacity == 0
        ? SOURCE_REGISTRY_DYNAMIC_INITIAL_CAPACITY
        : registry->capacity;

    if (capacity <= registry->count) {
      uint32_t new_capacity = SOURCE_REGISTRY_DYNAMIC_CAPACITY_GROW(capacity);

      // Number overflow protection.
      //
      // Assuming that `SOURCE_REGISTRY_DYNAMIC_CAPACITY_GROW` formula is
      // sensible and can’t overflow twice, or reach bigger number after an
      // overflow.
      if (new_capacity < capacity) return false;

      capacity = new_capacity;
    }

    // Ensure that the next entry fits.
    if (capacity <= registry->count) return false;

#if SIZE_MAX < UINT64_MAX
    if (capacity > SIZE_MAX / sizeof(*registry->files)) return false;
#endif

    SourceFile *files = memory_resize(
      &registry->memory,
      registry->files,
      (size_t)registry->capacity * sizeof(*files),
      (size_t)capacity * sizeof(*files)
    );
    if (files == NULL) return false;

    registry->files = files;
    registry->capacity = capacity;
  }

  if (registry->files == NULL) return false;

  *source_id = registry->count;
  registry->files[registry->count] = (SourceFile) {
    .path = path,
    .source = source,
    .length = length,
  };

  registry->count++;

  return true;
}

bool register_owned_source_file(
  SourceRegistry *registry,
  char *path,
  char *source,
  size_t length,
  uint32_t *source_id
) {
  return register_owned_source_file_sized(registry, path, source, length, length, source_id);
}

bool register_owned_source_file_sized(
  SourceRegistry *registry,
  char *path,
  char *source,
  size_t length,
  size_t allocation_size,
  uint32_t *source_id
) {
  if (allocation_size < length || (source == NULL && allocation_size != 0)) return false;
  if (!register_source_file(registry, path, source, length, source_id)) return false;
  registry->files[*source_id].owned = true;
  registry->files[*source_id].allocation_size = allocation_size;
  return true;
}

const SourceFile* get_source_file(const SourceRegistry *registry, uint32_t source_id) {
  if (
    registry == NULL ||
    registry->files == NULL ||
    source_id >= registry->count
  ) return NULL;
  return &registry->files[source_id];
}

void reset_macro_expansion_traces(SourceRegistry *registry) {
  if (registry == NULL) return;
  MacroExpansionTrace *trace = registry->macro_traces;
  while (trace != NULL) {
    MacroExpansionTrace *next = trace->next;
    memory_shred(&registry->memory, trace, sizeof(*trace));
    memory_deallocate(&registry->memory, trace);
    trace = next;
  }
  registry->macro_traces = NULL;
  if (registry->expression_macro_traces != NULL) {
    memory_reset(
      &registry->memory,
      (void*)registry->expression_macro_traces,
      (size_t)registry->expression_macro_trace_capacity
        * sizeof(*registry->expression_macro_traces)
    );
  }
}

void clean_source_registry(SourceRegistry *registry) {
  if (registry == NULL) return;
  reset_macro_expansion_traces(registry);
  if (registry->expression_macro_traces != NULL) {
    memory_deallocate(&registry->memory, (void*)registry->expression_macro_traces);
  }
  if (registry->files != NULL) {
    for (uint32_t i = 0; i < registry->count; ++i) {
      const SourceFile *file = &registry->files[i];
      if (!file->owned) continue;
      if (file->source != NULL) {
        memory_shred(&registry->memory, (void*)file->source, file->allocation_size);
        memory_deallocate(&registry->memory, (void*)file->source);
      }
      memory_shred(&registry->memory, (void*)file->path, strlen(file->path) + 1);
      memory_deallocate(&registry->memory, (void*)file->path);
    }
    if (registry->dynamic) {
      // Wipe unused descriptor slots as well as registered source entries.
      memory_shred(
        &registry->memory,
        registry->files,
        (size_t)registry->capacity * sizeof(*registry->files)
      );
      memory_deallocate(&registry->memory, registry->files);
    }
  }
  *registry = (SourceRegistry) {0};
}

bool set_source_include_location(
  SourceRegistry *registry,
  uint32_t source_id,
  ExpressionSourceLocation location
) {
  if (
    registry == NULL ||
    registry->files == NULL ||
    source_id >= registry->count ||
    source_id == 0 ||
    location.source_id >= source_id
  ) return false;

  registry->files[source_id].has_include_location = true;
  registry->files[source_id].include_location = location;
  return true;
}

void print_source_include_trace(
  FILE *stream,
  const SourceRegistry *registry,
  uint32_t source_id
) {
  if (stream == NULL) return;
  // A parent is always registered before its child, so IDs strictly decrease.
  // This also bounds traversal even for malformed registry entries.
  while (source_id != 0) {
    const SourceFile *file = get_source_file(registry, source_id);
    if (file == NULL || !file->has_include_location) return;

    const ExpressionSourceLocation *site = &file->include_location;
    if (site->source_id >= source_id) return;
    const SourceFile *parent = get_source_file(registry, site->source_id);
    if (parent == NULL) return;

    fprintf(
      stream,
      "Included from %s:%" PRIu32 ":%" PRIu32 "\n",
      parent->path,
      site->line,
      site->column
    );
    source_id = site->source_id;
  }
}

bool reserve_expression_macro_traces(SourceRegistry *registry, uint32_t capacity) {
  if (registry == NULL || capacity == 0) return false;
  if (capacity <= registry->expression_macro_trace_capacity) return true;
  #if SIZE_MAX <= UINT32_MAX
    if (capacity > (SIZE_MAX / sizeof(*registry->expression_macro_traces))) return false;
  #endif

  // The trace objects themselves stay in the registry’s ownership list.
  // Only their expression-indexed pointers move; new entries start NULL.
  size_t old_size =
    (size_t)registry->expression_macro_trace_capacity * sizeof(*registry->expression_macro_traces);
  size_t new_size = (size_t)capacity * sizeof(*registry->expression_macro_traces);
  const MacroExpansionTrace **traces = memory_resize(
    &registry->memory,
    registry->expression_macro_traces,
    old_size,
    new_size
  );
  if (traces == NULL) return false;
  memory_initialize(&registry->memory, (unsigned char*)traces + old_size, new_size - old_size);
  registry->expression_macro_traces = traces;
  registry->expression_macro_trace_capacity = capacity;
  return true;
}

const MacroExpansionTrace* register_macro_expansion_trace(
  SourceRegistry *registry,
  uint32_t expression_capacity,
  ExpressionSourceLocation call_location,
  ExpressionSourceLocation definition_location,
  const MacroExpansionTrace *parent
) {
  if (registry == NULL || expression_capacity == 0) return NULL;

  MacroExpansionTrace *trace = memory_allocate(&registry->memory, sizeof(*trace));
  if (trace == NULL) return NULL;

  // Lazily create the pointer table. Subsequent growth is deferred until a
  // traced expression actually needs a new slot. Keep the new trace private
  // until initial reservation succeeds; failure leaves the registry unchanged.
  if (
    registry->expression_macro_traces == NULL &&
    !reserve_expression_macro_traces(registry, expression_capacity)
  ) {
    memory_shred(&registry->memory, trace, sizeof(*trace));
    memory_deallocate(&registry->memory, trace);
    return NULL;
  }

  *trace = (MacroExpansionTrace) {
    .call_location = call_location,
    .definition_location = definition_location,
    .parent = parent,
    .next = registry->macro_traces,
  };

  // Keep the new trace in the registry’s ownership list even if this invocation
  // emits no runtime expressions. The `parent` link instead records nesting.
  registry->macro_traces = trace;
  return trace;
}

bool set_expression_macro_trace(
  SourceRegistry *registry,
  uint32_t expression_index,
  const MacroExpansionTrace *trace
) {
  if (
    registry == NULL ||
    registry->expression_macro_traces == NULL ||
    expression_index >= registry->expression_macro_trace_capacity
  ) return false;

  registry->expression_macro_traces[expression_index] = trace;
  return true;
}

void print_macro_expansion_trace(
  FILE *stream,
  const SourceRegistry *registry,
  uint32_t expression_index
) {
  if (
    stream == NULL ||
    registry == NULL ||
    registry->expression_macro_traces == NULL ||
    expression_index >= registry->expression_macro_trace_capacity
  ) return;

  const MacroExpansionTrace *trace = registry->expression_macro_traces[expression_index];
  uint32_t depth = 0;
  while (trace != NULL && depth < PARSER_MAX_DEPTH) {
    const SourceFile *source = get_source_file(registry, trace->call_location.source_id);
    if (source != NULL) {
      fprintf(
        stream,
        "Expanded from %s:%" PRIu32 ":%" PRIu32 "\n",
        source->path,
        trace->call_location.line,
        trace->call_location.column
      );
    }
    trace = trace->parent;
    depth++;
  }
}
