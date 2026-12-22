// A host may select any combination of byte orders independently for each destination.
#include <assert.h>
#include <stdio.h>

#include "../../src/stdlib-file-io-bytes.h"
#include "../../src/stdlib-print-bytes.h"
#include "../../src/storage.h"

static void check_groups(Interpreter *interpreter, unsigned int streams, unsigned int files) {
  const char *symbol_name;
  if (streams & 1u) { POPULATE_STDLIB_PRINT_BYTES_NATIVE(); }
  if (streams & 2u) { POPULATE_STDLIB_PRINT_BYTES_LE(); }
  if (streams & 4u) { POPULATE_STDLIB_PRINT_BYTES_BE(); }
  if (files & 1u) { POPULATE_STDLIB_FILE_IO_BYTES_NATIVE(); }
  if (files & 2u) { POPULATE_STDLIB_FILE_IO_BYTES_LE(); }
  if (files & 4u) { POPULATE_STDLIB_FILE_IO_BYTES_BE(); }

  static const char *const suffixes[] = { "", "-le", "-be" };
  static const char *const names[] = {
    "print-bytes", "println-bytes", "eprint-bytes", "eprintln-bytes",
    "write-file-bytes", "append-file-bytes",
  };
  size_t count = 0;
  for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
    unsigned int mask = i < 4 ? streams : files;
    for (size_t j = 0; j < sizeof(suffixes) / sizeof(suffixes[0]); ++j) {
      char name[SYMBOL_NAME_SIZE];
      int length = snprintf(name, sizeof(name), "%s%s", names[i], suffixes[j]);
      assert(length > 0 && (size_t)length < sizeof(name));
      Symbol *symbol = symbol_lookup(interpreter, name);
      if (mask & (1u << j)) {
        assert(symbol != NULL && symbol->kind == SYM_NATIVE_FUNCTION);
        assert(symbol->as.native_function != NULL);
        ++count;
      } else {
        assert(symbol == NULL);
      }
    }
  }
  assert(interpreter->symbol_count == count);
  clean_symbols(interpreter);
  return;

  symbol_define_fail:
    fprintf(stderr, "Unable to register %s\n", symbol_name);
    assert(false);
}

int main(void) {
  Expression expressions[1] = {0};
  ExpressionAllocation allocations[1] = {0};
  Symbol symbols[32] = {0};
  EvalRuntimeAllocation runtime[1] = {0};
  uint32_t deferred[1] = {0};
  InterpreterStorage storage = {
    .expressions = expressions,
    .expression_capacity = 1,
    .expression_allocations = allocations,
    .expression_allocation_capacity = 1,
    .symbols = symbols,
    .symbol_capacity = 32,
    .runtime_allocations = runtime,
    .runtime_allocation_capacity = 1,
    .deferred_expression_indices = deferred,
    .deferred_expression_capacity = 1,
  };
  Interpreter interpreter = {0};
  assert(configure_interpreter_storage(&interpreter, &storage));
  for (unsigned int streams = 0; streams < 8; ++streams) {
    for (unsigned int files = 0; files < 8; ++files) check_groups(&interpreter, streams, files);
  }
  return 0;
}
