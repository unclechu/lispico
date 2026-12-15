#include <string.h>

#include "storage.h"

// Release the optional program-sized table and invalidate qualified hashes.
// A borrowed table is wiped but remains owned by the host.
void clean_symbol_hash_cache(Interpreter *interpreter) {
  if (interpreter == NULL) return;

  if (interpreter->expression_allocation_hashes != NULL) {
    memory_shred(
      &interpreter->memory,
      interpreter->expression_allocation_hashes,
      (size_t)interpreter->expression_allocation_hash_capacity * sizeof(uint32_t)
    );
    if (interpreter->expression_allocation_hashes_owned)
      memory_deallocate(&interpreter->memory, interpreter->expression_allocation_hashes);
  }
  interpreter->expression_allocation_hashes = NULL;
  interpreter->expression_allocation_hash_capacity = 0;
  interpreter->expression_allocation_hashes_owned = false;
  interpreter->symbol_hash_cache_enabled = false;

  #if EVAL_SCOPED_HASH_CACHE_ENTRY_COUNT > 0
    memory_reset(
      &interpreter->memory,
      interpreter->scoped_hash_cache,
      sizeof(interpreter->scoped_hash_cache)
    );
    memory_reset(
      &interpreter->memory,
      interpreter->scoped_hash_cache_replace_way,
      sizeof(interpreter->scoped_hash_cache_replace_way)
    );
  #endif
}

void clean_symbol_index_cache(Interpreter *interpreter) {
  if (interpreter == NULL) return;
  #if EVAL_SYMBOL_INDEX_CACHE_ENTRY_COUNT > 0
    memory_reset(
      &interpreter->memory,
      interpreter->symbol_index_cache,
      sizeof(interpreter->symbol_index_cache)
    );
    memory_reset(
      &interpreter->memory,
      interpreter->symbol_index_cache_replace_way,
      sizeof(interpreter->symbol_index_cache_replace_way)
    );
  #endif
}

// Visit only text expressions, not array payloads (which can also have
// `TYPE_STRING` elements). Identical literals already share allocation indices.
static void fill_hashes(Interpreter *interpreter, uint32_t *hashes, uint32_t capacity) {
  if (capacity != 0)
    memory_initialize(&interpreter->memory, hashes, (size_t)capacity * sizeof(*hashes));

  for (uint32_t i = 0; i < interpreter->expression_count; ++i) {
    const Expression *expression = &interpreter->storage.expressions[i];
    if (expression->kind != EXPR_NAME && expression->kind != EXPR_STRING) continue;
    uint32_t index = expression->data;
    if (index >= capacity || hashes[index] != 0) continue;
    const ExpressionAllocation *allocation = get_expression_allocation(interpreter, index);
    if (
      allocation == NULL ||
      allocation->data == NULL ||
      allocation->length == 0 ||
      allocation->length >= SYMBOL_NAME_SIZE ||
      allocation->length >= allocation->size ||
      ((const char *)allocation->data)[allocation->length] != '\0' ||
      memchr(allocation->data, '\0', allocation->length) != NULL
    ) continue;

    hashes[index] = symbol_name_hash(allocation->data);
  }
}

bool prepare_symbol_hash_cache_with_storage(
  Interpreter *interpreter,
  uint32_t *hashes,
  uint32_t capacity
) {
  if (
    interpreter == NULL ||
    !interpreter->configured ||
    capacity < interpreter->expression_allocation_count ||
    (capacity != 0 && hashes == NULL) ||
    (hashes != NULL && hashes == interpreter->expression_allocation_hashes)
  ) return false;
  #if SIZE_MAX <= UINT32_MAX
    if (capacity > (SIZE_MAX / sizeof(*hashes))) return false;
  #endif

  clean_symbol_hash_cache(interpreter);
  fill_hashes(interpreter, hashes, capacity);
  interpreter->expression_allocation_hashes = hashes;
  interpreter->expression_allocation_hash_capacity = capacity;
  interpreter->symbol_hash_cache_enabled = true;
  return true;
}

bool prepare_symbol_hash_cache(Interpreter *interpreter) {
  if (interpreter == NULL || !interpreter->configured) return false;
  uint32_t count = interpreter->expression_allocation_count;
  #if SIZE_MAX <= UINT32_MAX
    if (count > (SIZE_MAX / sizeof(uint32_t))) return false;
  #endif

  uint32_t *hashes = NULL;
  if (count != 0) {
    hashes = memory_allocate(&interpreter->memory, (size_t)count * sizeof(*hashes));
    if (hashes == NULL) return false;
  }
  if (!prepare_symbol_hash_cache_with_storage(interpreter, hashes, count)) {
    if (hashes != NULL) memory_deallocate(&interpreter->memory, hashes);
    return false;
  }
  interpreter->expression_allocation_hashes_owned = hashes != NULL;
  return true;
}

String expression_name_string(const Interpreter *interpreter, uint32_t allocation_index) {
  const ExpressionAllocation *allocation = get_expression_allocation(interpreter, allocation_index);
  if (allocation == NULL) return (String) {0};

  String string = {
    .data = allocation->data,
    .base = allocation->data,
    .length = allocation->length,
    .nul_terminated = true,
    .has_expression_allocation = true,
    .name_allocation_index = allocation_index,
  };
  if (
    interpreter->symbol_hash_cache_enabled &&
    allocation_index < interpreter->expression_allocation_hash_capacity
  ) {
    string.name_hash = interpreter->expression_allocation_hashes[allocation_index];
    string.hash_valid = string.name_hash != 0;
  }
  return string;
}

#if EVAL_SCOPED_HASH_CACHE_ENTRY_COUNT > 0 || EVAL_SYMBOL_INDEX_CACHE_ENTRY_COUNT > 0
  // Mix the two indices with the same integer constants as the jump cache.
  // The key hash selects a cache bucket, not a slot in the symbol table.
  static uint32_t cache_bucket(
    uint32_t scope,
    uint32_t allocation,
    bool function_label,
    uint32_t count
  ) {
    uint32_t hash = (scope * 0x9e3779b1u);
    hash ^= (allocation * 0x85ebca6bu);
    // Separate the global and function-label queries even when they use
    // the same allocation. Both still compare the complete cache key.
    if (function_label) hash ^= 0xc2b2ae35u;
    hash ^= (hash >> 16u);
    // Two entries per bucket; the power-of-two bucket count permits masking.
    return hash & ((count / 2u) - 1u);
  }

  // The descriptor must refer to the entire current parsed allocation.
  // The index is not valid for writable copies, slices or arbitrary strings.
  static bool allocation_key(const Interpreter *interpreter, const String *metadata) {
    if (metadata == NULL || !metadata->has_expression_allocation) return false;
    const ExpressionAllocation *allocation = get_expression_allocation(
      interpreter,
      metadata->name_allocation_index
    );
    return (
      allocation != NULL &&
      allocation->data == metadata->data &&
      allocation->length == metadata->length
    );
  }
#endif

// Look up one exact namespace, not the result of a complete scope-chain search.
// Local activations and symbol kinds can change without changing the table slot.
Symbol* symbol_lookup_cached(
  Interpreter *interpreter,
  const char *name,
  const String *metadata,
  uint32_t scope_expression_index,
  bool function_label
) {
  if (interpreter == NULL || !interpreter->configured || name == NULL) return NULL;
  if (interpreter->storage.symbols == NULL) return NULL;
  // Function labels have a single global namespace, never a local scope.
  if (function_label) scope_expression_index = EXPR_NONE;

  #if EVAL_SCOPED_HASH_CACHE_ENTRY_COUNT > 0 || EVAL_SYMBOL_INDEX_CACHE_ENTRY_COUNT > 0
    bool keyed = (
      (interpreter->symbol_hash_cache_enabled || interpreter->symbol_index_cache_enabled) &&
      allocation_key(interpreter, metadata)
    );
  #endif

  #if EVAL_SYMBOL_INDEX_CACHE_ENTRY_COUNT > 0
    EvalSymbolIndexCacheEntry *index_entry = NULL;
    uint32_t index_bucket = 0;
    uint32_t index_way = 0;
    if (keyed && interpreter->symbol_index_cache_enabled) {
      index_bucket = cache_bucket(
        scope_expression_index,
        metadata->name_allocation_index,
        function_label,
        EVAL_SYMBOL_INDEX_CACHE_ENTRY_COUNT
      );
      // Multiplying by two gives the first entry of the selected bucket.
      EvalSymbolIndexCacheEntry *entries = &interpreter->symbol_index_cache[index_bucket * 2u];
      index_way = interpreter->symbol_index_cache_replace_way[index_bucket];
      for (uint32_t way = 0; way < 2u; ++way) {
        EvalSymbolIndexCacheEntry *entry = &entries[way];
        if (!entry->valid) {
          index_way = way;
          continue;
        }
        if (
          entry->scope_expression_index != scope_expression_index ||
          entry->name_allocation_index != metadata->name_allocation_index ||
          entry->function_label != function_label
        ) continue;

        // Positive results remain valid until the table is cleared. Negative
        // results must be rechecked after any insertion, including shadowing.
        if (
          entry->symbol_index != UINT32_MAX ||
          entry->symbol_count == interpreter->symbol_count
        ) {
          interpreter->symbol_index_cache_replace_way[index_bucket] = (uint8_t)(1u - way);
          return (
            entry->symbol_index == UINT32_MAX
              ? NULL
              : &interpreter->storage.symbols[entry->symbol_index]
          );
        }
        index_way = way;
        break;
      }
      index_entry = &entries[index_way];
    }
  #endif

  char qualified_name[SYMBOL_NAME_SIZE] = {'\0'};
  const char *lookup_name = name;
  Symbol *symbol = NULL;

  // Only form the qualified name after an index-cache miss. Actual symbol
  // hash collisions still require comparing the complete name in the table.
  if (function_label) {
    int length = snprintf(
      qualified_name,
      sizeof(qualified_name),
      EVAL_FN_LABEL_FORMAT_TEMPLATE,
      name
    );
    if (length <= 0 || (size_t)length >= sizeof(qualified_name)) goto finish;
    lookup_name = qualified_name;
  } else if (scope_expression_index != EXPR_NONE) {
    if (!local_symbol_name(scope_expression_index, name, &qualified_name)) goto finish;
    lookup_name = qualified_name;
  }

  uint32_t name_hash;
  if (
    lookup_name == name &&
    interpreter->symbol_hash_cache_enabled &&
    metadata != NULL &&
    metadata->hash_valid
  ) {
    name_hash = metadata->name_hash;
  } else {
    #if EVAL_SCOPED_HASH_CACHE_ENTRY_COUNT > 0
      if (keyed && interpreter->symbol_hash_cache_enabled && lookup_name != name) {
        // EXPR_NONE is reserved here for the function-label namespace.
        // Ordinary global hashes reside in the allocation-indexed table.
        uint32_t bucket = cache_bucket(
          scope_expression_index,
          metadata->name_allocation_index,
          function_label,
          EVAL_SCOPED_HASH_CACHE_ENTRY_COUNT
        );
        EvalScopedHashCacheEntry *entries = &interpreter->scoped_hash_cache[bucket * 2u];
        uint32_t replace = interpreter->scoped_hash_cache_replace_way[bucket];
        bool hit = false;
        for (uint32_t way = 0; way < 2u; ++way) {
          EvalScopedHashCacheEntry *entry = &entries[way];
          if (!entry->valid) {
            replace = way;
            continue;
          }
          if (
            entry->scope_expression_index == scope_expression_index &&
            entry->name_allocation_index == metadata->name_allocation_index
          ) {
            name_hash = entry->name_hash;
            replace = way;
            hit = true;
            break;
          }
        }
        if (!hit) {
          name_hash = symbol_name_hash(lookup_name);
          entries[replace] = (EvalScopedHashCacheEntry) {
            .scope_expression_index = scope_expression_index,
            .name_allocation_index = metadata->name_allocation_index,
            .name_hash = name_hash,
            .valid = true,
          };
        }
        // Mark the other way as least recently used.
        interpreter->scoped_hash_cache_replace_way[bucket] = (uint8_t)(1u - replace);
      } else
    #endif
    {
      name_hash = symbol_name_hash(lookup_name);
    }
  }
  symbol = symbol_lookup_hashed(interpreter, lookup_name, name_hash);
  goto finish;

  finish:
    #if EVAL_SYMBOL_INDEX_CACHE_ENTRY_COUNT > 0
      if (index_entry != NULL) {
        *index_entry = (EvalSymbolIndexCacheEntry) {
          .scope_expression_index = scope_expression_index,
          .name_allocation_index = metadata->name_allocation_index,
          .symbol_index =
            symbol == NULL
              ? UINT32_MAX
              : (uint32_t)(symbol - interpreter->storage.symbols),
          .symbol_count = interpreter->symbol_count,
          .function_label = function_label,
          .valid = true,
        };
        interpreter->symbol_index_cache_replace_way[index_bucket] = (uint8_t)(1u - index_way);
      }
    #endif
    if (function_label || scope_expression_index != EXPR_NONE)
      memory_shred(&interpreter->memory, qualified_name, sizeof(qualified_name));
    return symbol;
}
