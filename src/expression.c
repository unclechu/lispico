#include <string.h>

#include "expression.h"
#include "wipe-memory.h"
#include "storage.h"

void clean_expressions(Interpreter *interpreter) {
  if (interpreter == NULL || !interpreter->configured) return;

  clean_symbol_hash_cache(interpreter);
  clean_symbol_index_cache(interpreter);

  Expression *expressions = interpreter->storage.expressions;
  ExpressionSourceLocation *locations = interpreter->storage.expression_source_locations;
  ExpressionAllocation *allocations = interpreter->storage.expression_allocations;

  if (allocations != NULL)
    for (uint32_t i = 0; i < interpreter->expression_allocation_count; ++i) {
      ExpressionAllocation *allocation = &allocations[i];

      if (allocation->data != NULL) {
        memory_shred(&interpreter->memory, allocation->data, allocation->size);
        memory_deallocate(&interpreter->memory, allocation->data);
      }
    }

  interpreter->expression_allocation_count = 0;
  interpreter->expression_count = 0;

  // Parsed expression indices may be reused by the next source.
  #if EVAL_JUMP_CACHE_ENTRY_COUNT > 0
    memory_reset(&interpreter->memory, interpreter->jump_cache, sizeof(interpreter->jump_cache));
    memory_reset(
      &interpreter->memory,
      interpreter->jump_cache_replace_way,
      sizeof(interpreter->jump_cache_replace_way)
    );
  #endif

  if (expressions != NULL)
    memory_reset(
      &interpreter->memory,
      expressions,
      (size_t)interpreter->storage.expression_capacity
        * sizeof(*expressions)
    );

  if (locations != NULL)
    memory_reset(
      &interpreter->memory,
      locations,
      (size_t)interpreter->storage.expression_source_location_capacity
        * sizeof(*locations)
    );

  if (allocations != NULL)
    memory_reset(
      &interpreter->memory,
      allocations,
      (size_t)interpreter->storage.expression_allocation_capacity
        * sizeof(*allocations)
    );
}

const ExpressionSourceLocation* get_expression_source_location(
  const Interpreter *interpreter,
  uint32_t index
) {
  if (interpreter == NULL || !interpreter->configured) return NULL;
  if (interpreter->storage.expression_source_locations == NULL) return NULL;
  if (index >= interpreter->expression_count) return NULL;
  if (index >= interpreter->storage.expression_source_location_capacity) return NULL;

  const ExpressionSourceLocation *location =
    &interpreter->storage.expression_source_locations[index];
  if (location->line <= 0 || location->column <= 0) return NULL;
  return location;
}

bool allocate_expression(Interpreter *interpreter, uint32_t kind, uint32_t *index) {
  if (interpreter == NULL || !interpreter->configured || index == NULL) return false;
  // EXPR_NONE is reserved as a sentinel, never a valid expression index.
  if (interpreter->expression_count == EXPR_NONE) return false;
  if (!reserve_expression_storage(interpreter, interpreter->expression_count + 1u)) return false;

  *index = interpreter->expression_count;
  interpreter->storage.expressions[*index] = (Expression) {
    .kind = kind,
    .first_child = EXPR_NONE,
    .next = EXPR_NONE,
  };
  interpreter->expression_count++;
  return true;
}

bool allocate_expression_data(
  Interpreter *interpreter,
  const void *source,
  size_t size,
  ValueType element_type,
  uint32_t length,
  uint32_t *allocation_index
) {
  if (interpreter == NULL || !interpreter->configured || allocation_index == NULL) return false;
  if (size != 0 && source == NULL) return false;
  uint32_t index = interpreter->expression_allocation_count;
  if (index == UINT32_MAX) return false;
  // Preserve the fixed-storage failure path without allocating any payload.
  if (
    index >= interpreter->storage.expression_allocation_capacity &&
    (
      !interpreter->storage_growth.expression_allocations_owned ||
      index >= interpreter->storage_growth.expression_allocation_max_capacity
    )
  ) return false;

  void *data = NULL;

  if (size != 0) {
    data = memory_allocate(&interpreter->memory, size);
    if (data == NULL) return false;
    memcpy(data, source, size);
  }

  // Copy the payload before relocating its descriptors. If reservation fails,
  // the unregistered payload is still ours to wipe and release.
  if (!reserve_expression_allocation_storage(interpreter, index + 1u)) {
    if (data != NULL) {
      memory_shred(&interpreter->memory, data, size);
      memory_deallocate(&interpreter->memory, data);
    }
    return false;
  }

  interpreter->storage.expression_allocations[index] = (ExpressionAllocation) {
    .data = data,
    .size = size,
    .element_type = element_type,
    .length = length,
  };

  *allocation_index = index;
  interpreter->expression_allocation_count++;
  return true;
}

const ExpressionAllocation* get_expression_allocation(
  const Interpreter *interpreter,
  uint32_t index
) {
  if (interpreter == NULL || !interpreter->configured) return NULL;
  if (index >= interpreter->expression_allocation_count) return NULL;
  return &interpreter->storage.expression_allocations[index];
}
