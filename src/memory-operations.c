#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "memory-operations.h"
#include "wipe-memory.h"

static void default_initialize_memory(void *data, size_t size) {
  memset(data, 0, size);
}

static const MemoryOperations defaults = {
  .kind = MEMORY_SIMPLE,
  .as.simple = {
    .allocate = malloc,
    .allocate_initialized = calloc,
    .reallocate = realloc,
    .deallocate = free,
    .initialize = default_initialize_memory,
    .shred = wipe_memory,
  },
};

MemoryOperations default_memory_operations(void) {
  return defaults;
}

static const MemoryOperations* get_operations(const MemoryState *memory) {
  return (memory != NULL && memory->custom) ? &memory->operations : &defaults;
}

bool validate_memory_operations(const MemoryOperations *operations) {
  if (operations == NULL) return false;
  if (operations->kind == MEMORY_SIMPLE)
    return (
      operations->as.simple.allocate != NULL &&
      operations->as.simple.deallocate != NULL &&
      operations->as.simple.initialize != NULL
    );
  if (operations->kind == MEMORY_CONTEXTUAL)
    return (
      operations->as.contextual.allocate != NULL &&
      operations->as.contextual.deallocate != NULL &&
      operations->as.contextual.initialize != NULL
    );
  return false;
}

static bool has_shred(const MemoryOperations *operations) {
  return (
    operations->kind == MEMORY_SIMPLE
      ? operations->as.simple.shred != NULL
      : operations->as.contextual.shred != NULL
  );
}

bool memory_shredding_enabled(const MemoryState *memory) {
  return (
    (memory == NULL || !memory->shredding_disabled) &&
    has_shred(get_operations(memory))
  );
}

bool request_memory_shredding(MemoryState *memory, bool enabled) {
  if (memory == NULL) return false;
  if (memory->shredding_locked) return true;
  if (enabled && !has_shred(get_operations(memory))) return false;
  memory->shredding_disabled = !enabled;
  return true;
}

void* memory_allocate(const MemoryState *memory, size_t size) {
  const MemoryOperations *operations = get_operations(memory);
  if (operations->kind == MEMORY_SIMPLE) return operations->as.simple.allocate(size);
  return operations->as.contextual.allocate(operations->as.contextual.context, size);
}

void memory_deallocate(const MemoryState *memory, void *data) {
  if (data == NULL) return;
  const MemoryOperations *operations = get_operations(memory);
  if (operations->kind == MEMORY_SIMPLE) operations->as.simple.deallocate(data);
  else operations->as.contextual.deallocate(operations->as.contextual.context, data);
}

void memory_initialize(const MemoryState *memory, void *data, size_t size) {
  if (size == 0) return;
  const MemoryOperations *operations = get_operations(memory);
  if (operations->kind == MEMORY_SIMPLE) operations->as.simple.initialize(data, size);
  else operations->as.contextual.initialize(operations->as.contextual.context, data, size);
}

void memory_shred_enabled(const MemoryState *memory, void *data, size_t size) {
  if (size == 0 || !memory_shredding_enabled(memory)) return;
  const MemoryOperations *operations = get_operations(memory);
  if (operations->kind == MEMORY_SIMPLE) operations->as.simple.shred(data, size);
  else operations->as.contextual.shred(operations->as.contextual.context, data, size);
}

// Reused storage must be cleared even when secure erasure is disabled.
void memory_reset(const MemoryState *memory, void *data, size_t size) {
  if (memory_shredding_enabled(memory)) memory_shred(memory, data, size);
  else memory_initialize(memory, data, size);
}

void* memory_allocate_initialized(const MemoryState *memory, size_t count, size_t size) {
  if (size != 0 && (count > (SIZE_MAX / size))) return NULL;
  const MemoryOperations *operations = get_operations(memory);
  if (operations->kind == MEMORY_SIMPLE) {
    if (operations->as.simple.allocate_initialized != NULL)
      return operations->as.simple.allocate_initialized(count, size);
  } else if (operations->as.contextual.allocate_initialized != NULL) {
    return operations->as.contextual.allocate_initialized(
      operations->as.contextual.context,
      count,
      size
    );
  }
  size_t total = count * size;
  void *data = memory_allocate(memory, total);
  if (data != NULL) memory_initialize(memory, data, total);
  return data;
}

bool memory_can_reallocate(const MemoryState *memory) {
  if (memory_shredding_enabled(memory)) return false;
  const MemoryOperations *operations = get_operations(memory);
  return (
    operations->kind == MEMORY_SIMPLE
      ? operations->as.simple.reallocate != NULL
      : operations->as.contextual.reallocate != NULL
  );
}

// Preserve ownership on failure. Native reallocation may release the original
// allocation without an opportunity to shred it, so it is only safe when the
// effective policy does not require secure erasure.
void* memory_resize(const MemoryState *memory, void *data, size_t old_size, size_t new_size) {
  if (new_size == 0 || (data == NULL && old_size != 0)) return NULL;
  const MemoryOperations *operations = get_operations(memory);
  if (!memory_shredding_enabled(memory) && data != NULL) {
    if (operations->kind == MEMORY_SIMPLE) {
      if (operations->as.simple.reallocate != NULL)
        return operations->as.simple.reallocate(data, new_size);
    } else if (operations->as.contextual.reallocate != NULL) {
      return operations->as.contextual.reallocate(
        operations->as.contextual.context,
        data,
        new_size
      );
    }
  }
  void *replacement = memory_allocate(memory, new_size);
  if (replacement == NULL) return NULL;
  if (data != NULL) {
    size_t copy_size = old_size < new_size ? old_size : new_size;
    if (copy_size != 0) memcpy(replacement, data, copy_size);
    memory_shred(memory, data, old_size);
    memory_deallocate(memory, data);
  }
  return replacement;
}
