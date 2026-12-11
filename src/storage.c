#include <string.h>

#include "storage.h"
#include "wipe-memory.h"

// Calculate a capacity without overflowing either the index representation or
// the allocation size. Clamp before doubling so even UINT32_MAX is safe.
bool calculate_storage_growth_capacity(
  uint32_t current,
  uint32_t maximum,
  uint32_t required,
  size_t entry_size,
  uint32_t *capacity
) {
  if (
    capacity == NULL ||
    entry_size == 0 ||
    current == 0 ||
    current > maximum ||
    required > maximum ||
    maximum > (SIZE_MAX / entry_size)
  ) return false;

  while (current < required) {
    current =
      current > (maximum / 2u)
        ? maximum
        : (current * 2u);
  }
  *capacity = current;
  return true;
}

// Prepare a zero-initialized replacement without releasing the original table.
// Only live entries are copied; unused capacity must not retain stale data.
// Callers validate the allocation size and keep ownership until commit.
static void* allocate_table_replacement(
  const MemoryState *memory,
  const void *data,
  uint32_t count,
  uint32_t capacity,
  size_t entry_size
) {
  size_t size = (size_t)capacity * entry_size;
  void *replacement = memory_allocate_initialized(memory, 1u, size);
  if (replacement == NULL) return NULL;
  if (count != 0) memcpy(replacement, data, (size_t)count * entry_size);
  return replacement;
}

bool reserve_expression_storage(Interpreter *interpreter, uint32_t required) {
  if (interpreter == NULL || !interpreter->configured) return false;
  InterpreterStorage *storage = &interpreter->storage;
  if (required <= storage->expression_capacity) return true;
  if (!interpreter->storage_growth.expressions_owned) return false;

  uint32_t capacity;
  if (!calculate_storage_growth_capacity(
    storage->expression_capacity,
    interpreter->storage_growth.expression_max_capacity,
    required,
    sizeof(*storage->expressions),
    &capacity
  )) return false;

  // Without a location table there is only one allocation to commit. Native
  // realloc can move it safely when the effective policy permits relocation.
  if (
    storage->expression_source_locations == NULL &&
    memory_can_reallocate(&interpreter->memory)
  ) {
    size_t old_size = (size_t)storage->expression_capacity * sizeof(*storage->expressions);
    size_t new_size = (size_t)capacity * sizeof(*storage->expressions);
    Expression *expressions = memory_resize(
      &interpreter->memory,
      storage->expressions,
      old_size,
      new_size
    );
    if (expressions == NULL) return false;
    // Reset every unused entry, including previously reserved capacity.
    size_t used_size = (size_t)interpreter->expression_count * sizeof(*expressions);
    memory_initialize(
      &interpreter->memory,
      (unsigned char*)expressions + used_size,
      new_size - used_size
    );
    storage->expressions = expressions;
    storage->expression_capacity = capacity;
    return true;
  }

  // Expressions and locations share the same index space. Prepare both
  // replacements before releasing either original so a failed location
  // allocation cannot leave the two capacities out of sync.
  Expression *expressions = allocate_table_replacement(
    &interpreter->memory,
    storage->expressions,
    interpreter->expression_count,
    capacity,
    sizeof(*expressions)
  );
  if (expressions == NULL) return false;

  ExpressionSourceLocation *locations = NULL;
  if (storage->expression_source_locations != NULL) {
    // Configuration already validated the maximum location allocation size.
    locations = allocate_table_replacement(
      &interpreter->memory,
      storage->expression_source_locations,
      interpreter->expression_count,
      capacity,
      sizeof(*locations)
    );
    if (locations == NULL) {
      memory_shred(&interpreter->memory, expressions, (size_t)capacity * sizeof(*expressions));
      memory_deallocate(&interpreter->memory, expressions);
      return false;
    }
  }

  // Neither table has outstanding parser pointers across reservation. Wipe
  // the complete old allocations, including unused entries, before release.
  memory_shred(
    &interpreter->memory,
    storage->expressions,
    (size_t)storage->expression_capacity * sizeof(*expressions)
  );
  memory_deallocate(&interpreter->memory, storage->expressions);
  if (locations != NULL) {
    memory_shred(
      &interpreter->memory,
      storage->expression_source_locations,
      (size_t)storage->expression_source_location_capacity * sizeof(*locations)
    );
    memory_deallocate(&interpreter->memory, storage->expression_source_locations);
    storage->expression_source_locations = locations;
    storage->expression_source_location_capacity = capacity;
  }
  storage->expressions = expressions;
  storage->expression_capacity = capacity;
  return true;
}

bool reserve_expression_allocation_storage(Interpreter *interpreter, uint32_t required) {
  if (interpreter == NULL || !interpreter->configured) return false;
  InterpreterStorage *storage = &interpreter->storage;
  if (required <= storage->expression_allocation_capacity) return true;
  if (!interpreter->storage_growth.expression_allocations_owned) return false;

  uint32_t capacity;
  if (!calculate_storage_growth_capacity(
    storage->expression_allocation_capacity,
    interpreter->storage_growth.expression_allocation_max_capacity,
    required,
    sizeof(*storage->expression_allocations),
    &capacity
  )) return false;

  // Descriptors are an independent allocation: no paired location table
  // needs to be committed atomically with them.
  if (memory_can_reallocate(&interpreter->memory)) {
    size_t old_size =
      (size_t)storage->expression_allocation_capacity
        * sizeof(*storage->expression_allocations);
    size_t new_size = (size_t)capacity * sizeof(*storage->expression_allocations);
    ExpressionAllocation *allocations = memory_resize(
      &interpreter->memory,
      storage->expression_allocations,
      old_size,
      new_size
    );
    if (allocations == NULL) return false;
    size_t used_size = (size_t)interpreter->expression_allocation_count * sizeof(*allocations);
    memory_initialize(
      &interpreter->memory,
      (unsigned char*)allocations + used_size,
      new_size - used_size
    );
    storage->expression_allocations = allocations;
    storage->expression_allocation_capacity = capacity;
    return true;
  }

  // Only the descriptors move; their individually allocated payloads and
  // the indices stored in expressions remain unchanged.
  ExpressionAllocation *allocations = allocate_table_replacement(
    &interpreter->memory,
    storage->expression_allocations,
    interpreter->expression_allocation_count,
    capacity,
    sizeof(*allocations)
  );
  if (allocations == NULL) return false;
  memory_shred(
    &interpreter->memory,
    storage->expression_allocations,
    (size_t)storage->expression_allocation_capacity * sizeof(*allocations)
  );
  memory_deallocate(&interpreter->memory, storage->expression_allocations);
  storage->expression_allocations = allocations;
  storage->expression_allocation_capacity = capacity;
  return true;
}

static bool validate_storage_configuration(
  const InterpreterStorage *storage,
  const InterpreterStorageGrowth *growth
) {
  if (
    storage->expression_capacity == 0 ||
    storage->expression_allocation_capacity == 0 ||
    storage->runtime_allocations == NULL ||
    storage->runtime_allocation_capacity == 0 ||
    storage->deferred_expression_indices == NULL ||
    storage->deferred_expression_capacity == 0
  ) return false;

  // Owned tables must be allocated by the interpreter, never adopted from
  // the host. A fixed table has no separate growth limit.
  if (growth->expressions_owned) {
    if (
      storage->expressions != NULL ||
      storage->expression_source_locations != NULL ||
      growth->expression_max_capacity < storage->expression_capacity ||
      (
        storage->expression_source_location_capacity != 0 &&
        storage->expression_source_location_capacity != storage->expression_capacity
      )
    ) return false;
  }
  else {
    if (storage->expressions == NULL || growth->expression_max_capacity != 0) return false;

    // Borrowed source locations are optional and must cover every expression.
    if (
      (
        storage->expression_source_locations == NULL &&
        storage->expression_source_location_capacity != 0
      ) || (
        storage->expression_source_locations != NULL &&
        storage->expression_source_location_capacity < storage->expression_capacity
      )
    ) return false;
  }

  if (growth->expression_allocations_owned) {
    if (
      storage->expression_allocations != NULL ||
      growth->expression_allocation_max_capacity < storage->expression_allocation_capacity
    ) return false;
  }
  else if (
    storage->expression_allocations == NULL ||
    growth->expression_allocation_max_capacity != 0
  ) return false;

  // Parser-only configuration may omit symbol storage. Evaluation still
  // requires a table, which the host can attach after inspecting metadata.
  if ((storage->symbols == NULL) != (storage->symbol_capacity == 0)) return false;
  if (
    storage->symbol_capacity != 0 &&
    // Power of 2 is a must.
    (storage->symbol_capacity & (storage->symbol_capacity - 1u)) != 0
  ) return false;

  // Validate maximum capacities as well as initial capacities, including the
  // optional location table which will grow in lockstep with expressions.
  #if SIZE_MAX <= UINT32_MAX
    uint32_t expression_limit =
      growth->expressions_owned
        ? growth->expression_max_capacity
        : storage->expression_capacity;
    uint32_t allocation_limit =
      growth->expression_allocations_owned
        ? growth->expression_allocation_max_capacity
        : storage->expression_allocation_capacity;
    uint32_t location_limit =
      (
        growth->expressions_owned &&
        storage->expression_source_location_capacity != 0
      )
        ? expression_limit
        : storage->expression_source_location_capacity;

    if (
      expression_limit > (SIZE_MAX / sizeof(*storage->expressions)) ||
      location_limit > (SIZE_MAX / sizeof(*storage->expression_source_locations)) ||
      allocation_limit > (SIZE_MAX / sizeof(*storage->expression_allocations)) ||
      storage->symbol_capacity > (SIZE_MAX / sizeof(*storage->symbols)) ||
      storage->runtime_allocation_capacity > (SIZE_MAX / sizeof(*storage->runtime_allocations)) ||
      storage->deferred_expression_capacity
        > (SIZE_MAX / sizeof(*storage->deferred_expression_indices))
    ) return false;
  #endif

  return true;
}

// Release only interpreter-owned buffers. Both failed initial configuration
// and final destruction use this helper; borrowed buffers are never freed.
// Ordinary expression cleanup has already wiped the buffers at destruction.
static void free_owned_storage(
  const MemoryState *memory,
  const InterpreterStorage *storage,
  const InterpreterStorageGrowth *growth,
  bool already_wiped
) {
  if (growth->expressions_owned) {
    if (storage->expressions != NULL) {
      if (!already_wiped)
        memory_shred(
          memory,
          storage->expressions,
          (size_t)storage->expression_capacity * sizeof(*storage->expressions)
        );
      memory_deallocate(memory, storage->expressions);
    }
    if (storage->expression_source_locations != NULL) {
      if (!already_wiped)
        memory_shred(
          memory,
          storage->expression_source_locations,
          (size_t)storage->expression_source_location_capacity
            * sizeof(*storage->expression_source_locations)
        );
      memory_deallocate(memory, storage->expression_source_locations);
    }
  }
  if (growth->expression_allocations_owned && storage->expression_allocations != NULL) {
    if (!already_wiped)
      memory_shred(
        memory,
        storage->expression_allocations,
        (size_t)storage->expression_allocation_capacity * sizeof(*storage->expression_allocations)
      );
    memory_deallocate(memory, storage->expression_allocations);
  }
}

bool configure_interpreter_storage(Interpreter *interpreter, const InterpreterStorage *storage) {
  return configure_interpreter_storage_with_growth(interpreter, storage, NULL);
}

bool configure_interpreter_storage_with_growth(
  Interpreter *interpreter,
  const InterpreterStorage *storage,
  const InterpreterStorageGrowth *growth
) {
  return configure_interpreter_storage_with_memory(interpreter, storage, growth, NULL);
}

bool configure_interpreter_storage_with_memory(
  Interpreter *interpreter,
  const InterpreterStorage *storage,
  const InterpreterStorageGrowth *growth,
  const MemoryState *memory
) {
  MemoryState selected = {0};
  if (memory != NULL) selected = *memory;
  if (selected.custom && !validate_memory_operations(&selected.operations)) return false;
  if (
    selected.shredding_locked &&
    !selected.shredding_disabled &&
    !memory_shredding_enabled(&selected)
  ) return false;
  memory = &selected;
  if (interpreter == NULL || storage == NULL || interpreter->configured) return false;

  InterpreterStorageGrowth policy =
    growth == NULL
      ? (InterpreterStorageGrowth) {0}
      : *growth;
  if (!validate_storage_configuration(storage, &policy)) return false;

  // Keep the new buffers local until all allocations succeed. In particular,
  // the host’s existing buffers must not be initialized on a failed attempt.
  InterpreterStorage configured = *storage;
  if (policy.expressions_owned) {
    configured.expressions = memory_allocate_initialized(
      memory,
      configured.expression_capacity,
      sizeof(*configured.expressions)
    );
    if (configured.expressions == NULL) goto fail;

    if (configured.expression_source_location_capacity != 0) {
      configured.expression_source_locations = memory_allocate_initialized(
        memory,
        configured.expression_source_location_capacity,
        sizeof(*configured.expression_source_locations)
      );
      if (configured.expression_source_locations == NULL) goto fail;
    }
  }
  if (policy.expression_allocations_owned) {
    configured.expression_allocations = memory_allocate_initialized(
      memory,
      configured.expression_allocation_capacity,
      sizeof(*configured.expression_allocations)
    );
    if (configured.expression_allocations == NULL) goto fail;
  }

  // Commit ownership only after the complete configuration is available.
  *interpreter = (Interpreter) {
    .storage = configured,
    .storage_growth = policy,
    .current_native_call_expression_index = EXPR_NONE,
    .pending_jump_index = EXPR_NONE,
    .resume_target_index = EXPR_NONE,
    .eval_outcome = { .kind = EVAL_OK, .result = { .kind = SYM_EMPTY } },
    .configured = true,
  };

  interpreter->memory = selected;

  // Owned tables were initialized by their allocator; only now may we
  // initialize borrowed buffers, since configuration cannot fail after commit.
  if (!policy.expressions_owned) {
    memory_initialize(
      memory,
      configured.expressions,
      (size_t)configured.expression_capacity * sizeof(*configured.expressions)
    );
    if (configured.expression_source_locations != NULL)
      memory_initialize(
        memory,
        configured.expression_source_locations,
        (size_t)configured.expression_source_location_capacity
          * sizeof(*configured.expression_source_locations)
      );
  }
  if (!policy.expression_allocations_owned)
    memory_initialize(
      memory,
      configured.expression_allocations,
      (size_t)configured.expression_allocation_capacity * sizeof(*configured.expression_allocations)
    );
  if (configured.symbols != NULL)
    memory_initialize(
      memory,
      configured.symbols,
      (size_t)configured.symbol_capacity * sizeof(*configured.symbols)
    );
  memory_initialize(
    memory,
    configured.runtime_allocations,
    (size_t)configured.runtime_allocation_capacity * sizeof(*configured.runtime_allocations)
  );
  memory_initialize(
    memory,
    configured.deferred_expression_indices,
    (size_t)configured.deferred_expression_capacity
      * sizeof(*configured.deferred_expression_indices)
  );
  return true;

  fail:
    free_owned_storage(memory, &configured, &policy, false);
    return false;
}

void destroy_interpreter_storage(Interpreter *interpreter) {
  if (interpreter == NULL || !interpreter->configured) return;

  // Release runtime values and symbol references before releasing expression
  // data. Ordinary cleanup also wipes the borrowed table buffers.
  clean_evaluation(interpreter);
  clean_symbols(interpreter);
  clean_expressions(interpreter);
  free_owned_storage(
    &interpreter->memory,
    &interpreter->storage,
    &interpreter->storage_growth,
    true
  );

  // No table pointer or evaluation state may survive final destruction.
  memory_shred(&interpreter->memory, interpreter, sizeof(*interpreter));
  *interpreter = (Interpreter) {0};
}

// Attach a host-owned symbol table after parsing, before evaluation.
// This is not a resize: a table can be attached only once, while absent.
bool configure_interpreter_symbol_storage(
  Interpreter *interpreter,
  Symbol *symbols,
  uint32_t capacity
) {
  if (
    interpreter == NULL ||
    !interpreter->configured ||
    interpreter->storage.symbols != NULL ||
    interpreter->storage.symbol_capacity != 0 ||
    interpreter->symbol_count != 0 ||
    symbols == NULL ||
    capacity == 0 ||
    // Check for power of 2 requirement.
    (capacity & (capacity - 1u)) != 0
  ) return false;

  #if SIZE_MAX <= UINT32_MAX
    if (capacity > (SIZE_MAX / sizeof(*symbols))) return false;
  #endif

  memory_initialize(&interpreter->memory, symbols, (size_t)capacity * sizeof(*symbols));
  interpreter->storage.symbols = symbols;
  interpreter->storage.symbol_capacity = capacity;
  return true;
}
