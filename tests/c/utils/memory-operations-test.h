#pragma once

#include <assert.h>
#include <string.h>

#include "../../../src/parse.h"
#include "../../../src/storage.h"

// Track ownership separately from the interpreter. The allocator deliberately
// returns dirty memory so missing initialization is observable in both modes.
typedef struct {
  void *data;
  size_t size;
} MemoryTestAllocation;

typedef struct {
  MemoryTestAllocation allocations[2048];
  size_t count;
  size_t initialized_count;
  size_t reallocation_count;
  size_t initialize_count;
  size_t shred_count;
  size_t dirty_free_count;
  bool reject_allocation;
} MemoryTestContext;

static size_t find_test_allocation(MemoryTestContext *context, void *data) {
  for (size_t i = 0; i < context->count; ++i)
    if (context->allocations[i].data == data) return i;
  assert(false && "Unknown allocation");
  return 0;
}

static void record_test_allocation(MemoryTestContext *context, void *data, size_t size) {
  assert(context->count < (sizeof(context->allocations) / sizeof(*context->allocations)));
  context->allocations[context->count] = (MemoryTestAllocation) {data, size};
  context->count++;
}

static void* test_allocate(void *opaque, size_t size) {
  MemoryTestContext *context = opaque;
  if (context->reject_allocation) return NULL;
  void *data = malloc(size);
  assert(data != NULL);
  memset(data, 0xA5, size);
  record_test_allocation(context, data, size);
  return data;
}

static void* test_allocate_initialized(void *opaque, size_t count, size_t size) {
  MemoryTestContext *context = opaque;
  if (context->reject_allocation) return NULL;
  void *data = calloc(count, size);
  assert(data != NULL);
  record_test_allocation(context, data, count * size);
  context->initialized_count++;
  return data;
}

static void* test_reallocate(void *opaque, void *data, size_t size) {
  MemoryTestContext *context = opaque;
  if (context->reject_allocation) return NULL;
  size_t index = find_test_allocation(context, data);
  size_t old_size = context->allocations[index].size;
  void *replacement = realloc(data, size);
  assert(replacement != NULL);
  if (size > old_size) memset((char*)replacement + old_size, 0xA5, size - old_size);
  context->allocations[index] = (MemoryTestAllocation) {replacement, size};
  context->reallocation_count++;
  return replacement;
}

static void test_deallocate(void *opaque, void *data) {
  MemoryTestContext *context = opaque;
  size_t index = find_test_allocation(context, data);
  const unsigned char *bytes = data;
  for (size_t i = 0; i < context->allocations[index].size; ++i) {
    if (bytes[i] != 0) {
      context->dirty_free_count++;
      break;
    }
  }
  free(data);
  context->count--;
  context->allocations[index] = context->allocations[context->count];
}

static void test_initialize(void *opaque, void *data, size_t size) {
  MemoryTestContext *context = opaque;
  context->initialize_count++;
  memset(data, 0, size);
}

static void test_shred(void *opaque, void *data, size_t size) {
  MemoryTestContext *context = opaque;
  context->shred_count++;
  volatile unsigned char *bytes = data;
  for (size_t i = 0; i < size; ++i) bytes[i] = 0;
}

static MemoryState test_memory_state(MemoryTestContext *context) {
  return (MemoryState) {
    .custom = true,
    .operations = {
      .kind = MEMORY_CONTEXTUAL,
      .as.contextual = {
        .allocate = test_allocate,
        .allocate_initialized = test_allocate_initialized,
        .reallocate = test_reallocate,
        .deallocate = test_deallocate,
        .initialize = test_initialize,
        .shred = test_shred,
        .context = context,
      },
    },
  };
}

[[maybe_unused]]
static void check_memory_operations(void) {
  MemoryTestContext context = {0};
  MemoryState memory = test_memory_state(&context);
  assert(validate_memory_operations(&memory.operations));
  assert(memory_shredding_enabled(&memory));
  unsigned char *data = memory_allocate_initialized(&memory, 4, 2);
  assert(context.initialized_count == 1);
  assert(data[7] == 0);
  data[0] = 42;
  data = memory_resize(&memory, data, 8, 16);
  assert(data != NULL && data[0] == 42);
  assert(context.reallocation_count == 0 && context.dirty_free_count == 0);

  // Failed growth must leave the original allocation and its contents intact.
  context.reject_allocation = true;
  assert(memory_resize(&memory, data, 16, 32) == NULL);
  assert(context.count == 1 && data[0] == 42);
  context.reject_allocation = false;
  assert(request_memory_shredding(&memory, false));
  data = memory_resize(&memory, data, 16, 32);
  assert(data != NULL && data[0] == 42);
  assert(context.reallocation_count == 1);
  memory.operations.as.contextual.reallocate = NULL;
  data = memory_resize(&memory, data, 32, 64);
  assert(data != NULL && data[0] == 42);
  assert(context.reallocation_count == 1 && context.dirty_free_count == 1);
  memory_reset(&memory, data, 64);
  assert(data[0] == 0 && data[63] == 0);
  memory_deallocate(&memory, data);

  memory.operations.as.contextual.allocate_initialized = NULL;
  data = memory_allocate_initialized(&memory, 3, 5);
  assert(data != NULL && data[14] == 0);
  assert(context.initialize_count == 2);
  memory_deallocate(&memory, data);
  assert(memory_allocate_initialized(&memory, SIZE_MAX, 2) == NULL);
  memory.operations.as.contextual.shred = NULL;
  assert(!request_memory_shredding(&memory, true));
  memory.shredding_locked = true;
  assert(request_memory_shredding(&memory, true));
  assert(!memory_shredding_enabled(&memory));
  assert(context.count == 0);

  // The simple interface uses the standard C allocation signatures directly.
  MemoryState simple = {.custom = true, .operations = default_memory_operations()};
  assert(validate_memory_operations(&simple.operations));
  assert(simple.operations.as.simple.allocate == malloc);
  assert(simple.operations.as.simple.allocate_initialized == calloc);
  assert(simple.operations.as.simple.reallocate == realloc);
  assert(simple.operations.as.simple.deallocate == free);
}

typedef bool (*MemoryTestParser)(
  Interpreter*,
  const char*,
  size_t,
  const char*,
  SourceRegistry*,
  const ParseTimeDefinition*,
  ProgramMetadata*,
  char (*)[ERR_MSG_SIZE],
  ParseDiagnostic*
);

[[maybe_unused]]
static void check_memory_program(
  MemoryTestParser parse,
  const char *enable_program,
  const char *disable_program,
  const char *invalid_program,
  const char *toggle_program
) {
  for (unsigned int scenario = 0; scenario < 8; ++scenario) {
    MemoryTestContext context = {0};
    MemoryState memory = test_memory_state(&context);
    memory.shredding_disabled = scenario != 2 && scenario != 6;
    memory.shredding_locked = scenario == 1 || scenario == 2;
    if (scenario == 3) memory.operations.as.contextual.shred = NULL;
    if (scenario == 4) {
      memory.operations.as.contextual.allocate_initialized = NULL;
      memory.operations.as.contextual.reallocate = NULL;
    }
    Interpreter interpreter = {0};
    Symbol symbols[512];
    EvalRuntimeAllocation runtime[128];
    uint32_t deferred[64];
    InterpreterStorage storage = {
      .expression_capacity = 2,
      .expression_source_location_capacity = 2,
      .expression_allocation_capacity = 2,
      .symbols = symbols,
      .symbol_capacity = 512,
      .runtime_allocations = runtime,
      .runtime_allocation_capacity = 128,
      .deferred_expression_indices = deferred,
      .deferred_expression_capacity = 64,
    };
    InterpreterStorageGrowth growth = {
      .expressions_owned = true,
      .expression_max_capacity = 1024,
      .expression_allocations_owned = true,
      .expression_allocation_max_capacity = 1024,
    };
    assert(configure_interpreter_storage_with_memory(&interpreter, &storage, &growth, &memory));
    SourceRegistry registry = {.dynamic = true, .memory = memory};
    ProgramMetadata metadata = {0};
    ParseDiagnostic diagnostic = {0};
    char error[ERR_MSG_SIZE] = {0};
    const char *source = scenario == 2 ? disable_program : enable_program;
    if (scenario == 5) source = invalid_program;
    if (scenario == 7) source = toggle_program;
    uint32_t id;
    assert(register_source_file(&registry, "memory-test", source, strlen(source), &id));
    assert(id == 0);
    bool success = parse(
      &interpreter,
      source,
      strlen(source),
      NULL,
      &registry,
      NULL,
      &metadata,
      &error,
      &diagnostic
    );
    if (scenario == 3 || scenario == 5) {
      assert(!success);
      assert(strstr(error, scenario == 3 ? "Host does not provide" : "take no arguments"));
    } else {
      if (!success) fprintf(stderr, "Parse failed: %s\n", error);
      assert(success);
      assert(memory_shredding_enabled(&interpreter.memory) == (scenario != 1 && scenario != 7));
      assert(metadata.instructions_count == (scenario == 7 ? 2 : 1));
      // A toggle back to disabled must not hide earlier parse-time shredding.
      if (scenario == 7) assert(context.shred_count > 0);
      size_t shreds_before_evaluation = context.shred_count;
      EvalOutcome result = evaluate(&interpreter, NULL, NULL);
      if (result.kind != EVAL_OK) fprintf(stderr, "Evaluation failed: %s\n", result.as.fail_msg);
      assert(result.kind == EVAL_OK);
      assert(result.result.kind == SYM_VARIABLE);
      assert(result.result.as.value.type == TYPE_U32);
      assert(result.result.as.value.as.u32 == 42);
      if (scenario == 7) assert(context.shred_count == shreds_before_evaluation);
    }
    // Independently owned metadata and registry allocations must remain
    // releasable after the interpreter has been destroyed.
    destroy_interpreter_storage(&interpreter);
    free_program_metadata(&metadata);
    clean_source_registry(&registry);
    assert(context.count == 0);
    if (scenario == 1 || scenario == 3 || scenario == 5) {
      assert(context.shred_count == 0);
      assert(context.dirty_free_count > 0);
    } else {
      assert(context.shred_count > 0);
      if (scenario == 2 || scenario == 6) assert(context.dirty_free_count == 0);
    }
    if (scenario == 4) assert(context.initialized_count == 0);
  }
}
