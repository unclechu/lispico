#include <inttypes.h>
#include <string.h>

#include "storage-usage.h"

// Use binary units and retain the exact byte count for larger sizes, so the
// rounded display never obscures the actual amount of allocated storage.
static void print_bytes(FILE *stream, uintmax_t bytes) {
  if (bytes >= 1048576u)
    fprintf(stream, "%.2Lf MiB (%" PRIuMAX " bytes)", (long double)bytes / 1048576u, bytes);
  else if (bytes >= 1024u)
    fprintf(stream, "%.2Lf KiB (%" PRIuMAX " bytes)", (long double)bytes / 1024u, bytes);
  else
    fprintf(stream, "%" PRIuMAX " bytes", bytes);
}

// A table consumes its entire allocated capacity, not just its used entries.
// Show both amounts, but count the allocated amount only once in the total.
static uintmax_t print_table(
  FILE *stream,
  const char *name,
  uintmax_t used,
  uintmax_t capacity,
  size_t entry_size
) {
  fprintf(stream, "  %s: %" PRIuMAX " / %" PRIuMAX " entries; used ", name, used, capacity);
  print_bytes(stream, used * entry_size);
  fputs("; allocated ", stream);
  uintmax_t allocated = capacity * entry_size;
  print_bytes(stream, allocated);
  fputc('\n', stream);
  return allocated;
}

static void print_payload(FILE *stream, const char *name, uintmax_t count, uintmax_t bytes) {
  fprintf(stream, "  %s: %" PRIuMAX " entries; allocated ", name, count);
  print_bytes(stream, bytes);
  fputc('\n', stream);
}

void print_interpreter_storage_usage(
  FILE *stream,
  const Interpreter *interpreter,
  const SourceRegistry *registry,
  const ProgramMetadata *metadata,
  size_t source_length,
  size_t source_capacity,
  bool with_runtime
) {
  const InterpreterStorage *storage = &interpreter->storage;
  uintmax_t parser_bytes = 0;

  fputs("\n——— Storage usage ———\n", stream);

  fputs("\nParser storage:\n", stream);
  parser_bytes += print_table(
    stream,
    "Expressions",
    interpreter->expression_count,
    storage->expression_capacity,
    sizeof(*storage->expressions)
  );
  parser_bytes += print_table(
    stream,
    "Expression allocation table",
    interpreter->expression_allocation_count,
    storage->expression_allocation_capacity,
    sizeof(*storage->expression_allocations)
  );

  uint32_t hash_count = 0;
  for (uint32_t i = 0; i < interpreter->expression_allocation_hash_capacity; ++i)
    if (interpreter->expression_allocation_hashes[i] != 0) hash_count++;
  parser_bytes += print_table(
    stream,
    "Expression allocation hashes",
    hash_count,
    interpreter->expression_allocation_hash_capacity,
    sizeof(uint32_t)
  );

  // Each descriptor records the actual size of its backing allocation. Names,
  // string terminators, array elements and descriptors are therefore counted
  // without traversing expression references or counting deduplicated data twice.
  uintmax_t expression_data_bytes = 0;
  for (uint32_t i = 0; i < interpreter->expression_allocation_count; ++i)
    expression_data_bytes += storage->expression_allocations[i].size;
  print_payload(
    stream,
    "Expression data",
    interpreter->expression_allocation_count,
    expression_data_bytes
  );
  parser_bytes += expression_data_bytes;

  // Count actual recorded locations rather than assuming that every expression
  // has one. A disabled map has zero capacity and contributes no bytes.
  uint32_t location_count = 0;
  if (storage->expression_source_locations != NULL)
    for (uint32_t i = 0; i < interpreter->expression_count; ++i)
      if (get_expression_source_location(interpreter, i) != NULL) location_count++;
  parser_bytes += print_table(
    stream,
    "Expression source locations",
    location_count,
    storage->expression_source_location_capacity,
    sizeof(*storage->expression_source_locations)
  );

  // The host’s main input buffer is not owned by the registry. Count it once
  // even when source mapping is disabled; included buffers are counted below.
  fputs("  Main source buffer: used ", stream);
  print_bytes(stream, source_length);
  fputs("; allocated ", stream);
  print_bytes(stream, source_capacity);
  fputc('\n', stream);
  parser_bytes += source_capacity;

  if (registry != NULL) {
    parser_bytes += print_table(
      stream,
      "Source file table",
      registry->count,
      registry->capacity,
      sizeof(*registry->files)
    );
    uintmax_t source_bytes = 0;
    uint32_t owned_count = 0;
    for (uint32_t i = 0; i < registry->count; ++i) {
      const SourceFile *file = &registry->files[i];
      if (!file->owned) continue;
      // Each included occurrence owns its own full source buffer and path.
      source_bytes += file->allocation_size;
      source_bytes += strlen(file->path) + 1u; // +1 for the path terminator.
      owned_count++;
    }
    print_payload(stream, "Included source buffers and paths", owned_count, source_bytes);
    parser_bytes += source_bytes;

    uint32_t traced_count = 0;
    for (uint32_t i = 0; i < registry->expression_macro_trace_capacity; ++i)
      if (registry->expression_macro_traces[i] != NULL) traced_count++;
    parser_bytes += print_table(
      stream,
      "Macro provenance table",
      traced_count,
      registry->expression_macro_trace_capacity,
      sizeof(*registry->expression_macro_traces)
    );
    // Walk the ownership list, not the per-expression pointers or parent links.
    // Several expressions can share a trace, including nested expansion traces.
    uintmax_t trace_count = 0;
    for (
      const MacroExpansionTrace *trace = registry->macro_traces;
      trace != NULL;
      trace = trace->next
    ) trace_count++;
    uintmax_t trace_bytes = trace_count * sizeof(MacroExpansionTrace);
    print_payload(stream, "Macro expansion traces", trace_count, trace_bytes);
    parser_bytes += trace_bytes;
  }

  if (metadata != NULL) {
    uintmax_t metadata_bytes = 0;
    for (
      const ProgramInstruction *instruction = metadata->instructions;
      instruction != NULL;
      instruction = instruction->next
    ) {
      metadata_bytes += sizeof(*instruction);
      metadata_bytes += strlen(instruction->name) + 1u; // Include the name terminator.
      for (const ProgramMetadataArg *arg = instruction->args; arg != NULL; arg = arg->next) {
        metadata_bytes += sizeof(*arg);
        if (arg->value.type == TYPE_STRING)
          metadata_bytes += arg->value.as.string.length + 1u; // Include the string terminator.
      }
    }
    print_payload(stream, "Program instructions", metadata->instructions_count, metadata_bytes);
    parser_bytes += metadata_bytes;
  }

  fputs("  Parser total: ", stream);
  print_bytes(stream, parser_bytes);
  fputc('\n', stream);

  uintmax_t runtime_bytes = 0;
  if (with_runtime) {
    fputs("\nRuntime storage:\n", stream);
    runtime_bytes += print_table(
      stream,
      "Symbols",
      interpreter->symbol_count,
      storage->symbol_capacity,
      sizeof(*storage->symbols)
    );
    runtime_bytes += print_table(
      stream,
      "Runtime allocation table",
      interpreter->runtime_allocation_count,
      storage->runtime_allocation_capacity,
      sizeof(*storage->runtime_allocations)
    );

    // The tracker owns actual runtime buffers, including arrays of String
    // descriptors and separately allocated string elements. References and
    // slices in symbols do not add another allocation. Uncollected garbage is
    // still allocated at this point and must be included in the snapshot.
    uintmax_t runtime_data_bytes = 0;
    for (uint32_t i = 0; i < interpreter->runtime_allocation_count; ++i)
      runtime_data_bytes += storage->runtime_allocations[i].size;
    print_payload(
      stream,
      "Runtime data",
      interpreter->runtime_allocation_count,
      runtime_data_bytes
    );
    runtime_bytes += runtime_data_bytes;

    runtime_bytes += print_table(
      stream,
      "Deferred expressions",
      interpreter->deferred_expression_count,
      storage->deferred_expression_capacity,
      sizeof(*storage->deferred_expression_indices)
    );
#if EVAL_JUMP_CACHE_ENTRY_COUNT > 0
    uint32_t jump_count = 0;
    for (uint32_t i = 0; i < EVAL_JUMP_CACHE_ENTRY_COUNT; ++i)
      if (interpreter->jump_cache[i].valid) jump_count++;
    runtime_bytes += print_table(
      stream,
      "Jump cache",
      jump_count,
      EVAL_JUMP_CACHE_ENTRY_COUNT,
      sizeof(*interpreter->jump_cache)
    );
    fputs("  Jump cache replacement state: allocated ", stream);
    print_bytes(stream, sizeof(interpreter->jump_cache_replace_way));
    fputc('\n', stream);
    runtime_bytes += sizeof(interpreter->jump_cache_replace_way);
#endif
#if EVAL_SCOPED_HASH_CACHE_ENTRY_COUNT > 0
    uint32_t scoped_hash_count = 0;
    for (uint32_t i = 0; i < EVAL_SCOPED_HASH_CACHE_ENTRY_COUNT; ++i)
      if (interpreter->scoped_hash_cache[i].valid) scoped_hash_count++;
    runtime_bytes += print_table(
      stream,
      "Scoped hash cache",
      scoped_hash_count,
      EVAL_SCOPED_HASH_CACHE_ENTRY_COUNT,
      sizeof(*interpreter->scoped_hash_cache)
    );
    fputs("  Scoped hash cache replacement state: allocated ", stream);
    print_bytes(stream, sizeof(interpreter->scoped_hash_cache_replace_way));
    fputc('\n', stream);
    runtime_bytes += sizeof(interpreter->scoped_hash_cache_replace_way);
#endif
#if EVAL_SYMBOL_INDEX_CACHE_ENTRY_COUNT > 0
    uint32_t symbol_index_count = 0;
    for (uint32_t i = 0; i < EVAL_SYMBOL_INDEX_CACHE_ENTRY_COUNT; ++i)
      if (interpreter->symbol_index_cache[i].valid) symbol_index_count++;
    runtime_bytes += print_table(
      stream,
      "Symbol index cache",
      symbol_index_count,
      EVAL_SYMBOL_INDEX_CACHE_ENTRY_COUNT,
      sizeof(*interpreter->symbol_index_cache)
    );
    fputs("  Symbol index cache replacement state: allocated ", stream);
    print_bytes(stream, sizeof(interpreter->symbol_index_cache_replace_way));
    fputc('\n', stream);
    runtime_bytes += sizeof(interpreter->symbol_index_cache_replace_way);
#endif
    fputs("  Runtime total: ", stream);
    print_bytes(stream, runtime_bytes);
    fputc('\n', stream);
  }

  fputs("\nTotal storage: ", stream);
  print_bytes(stream, parser_bytes + runtime_bytes);
  fputc('\n', stream);
}
