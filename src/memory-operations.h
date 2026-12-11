#pragma once

#include <stdbool.h>
#include <stddef.h>

typedef enum {
  MEMORY_SIMPLE = 0,
  MEMORY_CONTEXTUAL,
} MemoryOperationsKind;

typedef struct {
  void* (*allocate)(size_t size);
  void* (*allocate_initialized)(size_t count, size_t size);
  void* (*reallocate)(void *data, size_t size);
  void (*deallocate)(void *data);
  void (*initialize)(void *data, size_t size);
  void (*shred)(void *data, size_t size);
} SimpleMemoryOperations;

typedef struct {
  void* (*allocate)(void *context, size_t size);
  void* (*allocate_initialized)(void *context, size_t count, size_t size);
  void* (*reallocate)(void *context, void *data, size_t size);
  void (*deallocate)(void *context, void *data);
  void (*initialize)(void *context, void *data, size_t size);
  void (*shred)(void *context, void *data, size_t size);
  void *context;
} ContextualMemoryOperations;

// The callbacks and their context must remain valid until all allocations made
// through this interface have been released, including separately owned results.
typedef struct {
  MemoryOperationsKind kind;
  union {
    SimpleMemoryOperations simple;
    ContextualMemoryOperations contextual;
  } as;
} MemoryOperations;

// A zero-initialized state uses the default allocator with shredding enabled.
// A configured state owns a copy of the interface, not the allocator context.
typedef struct {
  MemoryOperations operations;
  bool custom;
  bool shredding_disabled;
  bool shredding_locked;
} MemoryState;

MemoryOperations default_memory_operations(void);
bool validate_memory_operations(const MemoryOperations *operations);
bool memory_shredding_enabled(const MemoryState *memory);
bool request_memory_shredding(MemoryState *memory, bool enabled);

void* memory_allocate(const MemoryState *memory, size_t size);
void* memory_allocate_initialized(const MemoryState *memory, size_t count, size_t size);
void memory_deallocate(const MemoryState *memory, void *data);
void memory_initialize(const MemoryState *memory, void *data, size_t size);
// Keep the disabled path inline: temporary stack cleanup is a hot path.
void memory_shred_enabled(const MemoryState *memory, void *data, size_t size);
static inline void memory_shred(const MemoryState *memory, void *data, size_t size) {
  if (size == 0 || (memory != NULL && memory->shredding_disabled)) return;
  memory_shred_enabled(memory, data, size);
}

bool memory_can_reallocate(const MemoryState *memory);
void memory_reset(const MemoryState *memory, void *data, size_t size);
void* memory_resize(const MemoryState *memory, void *data, size_t old_size, size_t new_size);
