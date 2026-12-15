#include <inttypes.h>
#include <stdlib.h>
#include <string.h>

#include "stdlib-variables.h"
#include "stdlib-validation-utils.h"
#include "symbol-error.h"
#include "symbol-print.h"
#include "wipe-memory.h"
#include "evaluate.h"

// Extract variable name from a `Datum`
bool get_variable_name(const Datum *datum, char (*name)[SYMBOL_NAME_SIZE]) {
  if (datum->kind != SYM_VARIABLE || datum->as.value.type != TYPE_STRING) return false;
  String string = datum->as.value.as.string;

  if (
    string.data == NULL ||
    string.length == 0 ||
    string.length >= sizeof(*name) ||
    // The string length must not include string terminator
    memchr(string.data, '\0', string.length) != NULL
  ) return false;

  memcpy(*name, string.data, string.length);
  (*name)[string.length] = '\0';
  return true;
}

// Return a symbol’s stored name when it is visible in the requested listing.
// The global listing includes every occupied symbol-table slot. The scoped
// listing omits inactive locals and symbols masked by nearer scopes.
//
// - `true` and `*result != NULL` → Symbol is visible
// - `true` and `*result == NULL` → Symbol is not visible
// - `false` and `*result == NULL` → Evaluation failure was reported
static bool enumerated_symbol_name(
  Interpreter *interpreter,
  const Symbol *symbol,
  bool scoped,
  const char **result
) {
  *result = NULL;

  // Global enumeration returns all occupied entries without scope filtering.
  // Symbol is not visible (not defined).
  if (symbol->kind == SYM_EMPTY) return true;

  // Forward name as-is for non-scoped symbol enumeration.
  if (!scoped) {
    *result = symbol->name;
    return true;
  }

  // Below code runs only for scoped `(local-variables)`.

  // Global symbols are visible only when no local symbol masks them.
  // Use the regular scoped lookup to determine which symbol takes precedence.
  if (!symbol->defined_as_local) {
    if (symbol_lookup_scoped(interpreter, symbol->name) == symbol) {
      *result = symbol->name;
    }
    return true;
  }

  // Local symbols retain their `_LOCAL_N_` names in the returned array.
  // Check the original unprefixed name only to determine shadowing.
  //
  // Traverse the visible `(do)` scopes from innermost to outermost.
  // Inactive scopes and hidden function caller scopes are not included.
  for (
    const EvalLocalScopeFrame *scope = interpreter->local_scope;
    scope != NULL;
    scope = scope->previous
  ) {
    // Generate the scope-specific prefix using the shared naming convention.
    char prefix[SYMBOL_NAME_SIZE] = {'\0'};
    if (!local_symbol_name(scope->expression_index, "", &prefix)) {
      memory_shred(&interpreter->memory, prefix, sizeof(prefix));
      report_evaluation_failure(
        interpreter,
        "(local-variables) failed to construct local symbol prefix"
      );
      return false;
    }

    size_t prefix_length = strlen(prefix);

    // Check whether the symbol belongs to this scope, then resolve its
    // unprefixed name to verify that this exact symbol is visible.
    // A nearer local symbol may mask it, even if both symbols still exist.
    if (strncmp(symbol->name, prefix, prefix_length) == 0) {
      const char *name = symbol->name + prefix_length;
      bool visible = *name != '\0' && symbol_lookup_scoped(interpreter, name) == symbol;
      memory_shred(&interpreter->memory, prefix, sizeof(prefix));

      // Return the original stored name, not its unprefixed counterpart.
      if (visible) {
        *result = symbol->name;
        return true;
      }

      continue;
    }
    memory_shred(&interpreter->memory, prefix, sizeof(prefix));
  }

  // The local symbol does not belong to any visible scope.
  return true;
}

// (variables) and (local-variables) — Return stored symbol names.
static Datum std_variables_impl(
  Interpreter *interpreter,
  size_t argc,
  bool scoped
) {
  Datum return_value = { .kind = SYM_EMPTY };
  char fail_msg[ERR_MSG_SIZE] = {'\0'};
  const char *fn_name = scoped ? "local-variables" : "variables";

  if (!validate_argc(interpreter, fn_name, &fail_msg, 0, argc)) return return_value;

  // Include every defined symbol, including labels, native functions,
  // and local entries left in the hash table after scope cleanup.
  size_t count = 0;
  for (uint32_t i = 0; i < interpreter->storage.symbol_capacity; ++i) {
    const Symbol *symbol = &interpreter->storage.symbols[i];
    const char *name = NULL;
    if (!enumerated_symbol_name(interpreter, symbol, scoped, &name)) return return_value;
    if (name != NULL) ++count;
  }

  if (count > UINT32_MAX || count > (SIZE_MAX / sizeof(String))) {
    snprintf(fail_msg, sizeof(fail_msg), "(%s) resulting array is too large", fn_name);
    goto fail;
  }

  // Allocate only the mutable array of descriptors. Each element borrows its
  // symbol-table name as an immutable reference, without allocating its bytes.
  String *names = allocate_runtime_data(interpreter, count * sizeof(*names));
  if (names == NULL) goto allocation_failed;
  memory_initialize(&interpreter->memory, names, count == 0 ? 1 : count * sizeof(*names));

  // Store borrowed, NUL-terminated names. These remain valid until the
  // symbol table is cleaned; an immutable element cannot modify its name.
  size_t index = 0;
  for (uint32_t i = 0; i < interpreter->storage.symbol_capacity; ++i) {
    const Symbol *symbol = &interpreter->storage.symbols[i];
    const char *name = NULL;
    if (!enumerated_symbol_name(interpreter, symbol, scoped, &name)) return return_value;
    if (name == NULL) continue;

    size_t length = strlen(name);
    names[index++] = (String) {
      .data = name,
      .length = length,
      .base = name,
      .immutable_ref = true,
      .nul_terminated = true,
    };
  }

  return_value = (Datum) {
    .kind = SYM_ARRAY,
    .as.array = {
      .element_type = TYPE_STRING,
      .length = (uint32_t)count,
      .data = names,
      .base = names,
    },
  };

  return return_value;

  allocation_failed:
    snprintf(
      fail_msg,
      sizeof(fail_msg),
      "(%s) runtime allocation failed (OOM or allocation capacity reached)",
      fn_name
    );
    goto fail;

  fail:
    report_evaluation_failure(interpreter, fail_msg);
    memory_shred(&interpreter->memory, fail_msg, sizeof(fail_msg));
    return return_value;
}

Datum std_variables(Interpreter *interpreter, const Datum*, size_t argc) {
  return std_variables_impl(interpreter, argc, false);
}

Datum std_local_variables(Interpreter *interpreter, const Datum*, size_t argc) {
  return std_variables_impl(interpreter, argc, true);
}

// (get "NAME") — Read a variable by its evaluated string name.
Datum std_get(Interpreter *interpreter, const Datum *args, size_t argc) {
  Datum return_value = { .kind = SYM_EMPTY };
  char fail_msg[ERR_MSG_SIZE] = {'\0'};
  const char fn_name[] = "get";
  char symbol_name[SYMBOL_NAME_SIZE] = {'\0'};

  if (!validate_argc(interpreter, fn_name, &fail_msg, 1, argc)) return return_value;

  if (!get_variable_name(&args[0], &symbol_name)) {
    snprintf(fail_msg, sizeof(fail_msg), "(%s) invalid variable name", fn_name);
    goto fail;
  }

  const Symbol *symbol = symbol_lookup_scoped_cached(
    interpreter,
    symbol_name,
    &args[0].as.value.as.string
  );
  if (symbol == NULL) {
    snprintf(fail_msg, sizeof(fail_msg), "(%s) variable “%s” is not defined", fn_name, symbol_name);
    goto fail;
  }

  switch (symbol->kind) {
    case SYM_VARIABLE:
      return (Datum) { .kind = SYM_VARIABLE, .as.value = symbol->as.variable };
    case SYM_ARRAY:
      return (Datum) { .kind = SYM_ARRAY, .as.array = symbol->as.array };
    case SYM_LABEL:
      return (Datum) { .kind = SYM_LABEL, .as.instruction_index = symbol->as.instruction_index };
    default:
      snprintf(
        fail_msg,
        sizeof(fail_msg),
        "(%s) symbol “%s” is not a variable or array",
        fn_name,
        symbol_name
      );
      goto fail;
  }

  fail:
    report_evaluation_failure(interpreter, fail_msg);
    memory_shred(&interpreter->memory, fail_msg, sizeof(fail_msg));
    return return_value;
}

// (var-ref "NAME") — Return the stored name of a visible scalar or array variable.
// This is a name-based reference, not an activation-aware reference value.
Datum std_var_ref(Interpreter *interpreter, const Datum *args, size_t argc) {
  Datum return_value = { .kind = SYM_EMPTY };
  char fail_msg[ERR_MSG_SIZE] = {'\0'};
  const char fn_name[] = "var-ref";
  char symbol_name[SYMBOL_NAME_SIZE] = {'\0'};

  if (!validate_argc(interpreter, fn_name, &fail_msg, 1, argc)) return return_value;

  if (!get_variable_name(&args[0], &symbol_name)) {
    snprintf(fail_msg, sizeof(fail_msg), "(%s) invalid variable name", fn_name);
    goto fail;
  }

  // Use ordinary scoped variable lookup, not function-aware introspection.
  const Symbol *symbol = symbol_lookup_scoped_cached(
    interpreter,
    symbol_name,
    &args[0].as.value.as.string
  );
  if (symbol == NULL) {
    snprintf(fail_msg, sizeof(fail_msg), "(%s) variable “%s” is not defined", fn_name, symbol_name);
    goto fail;
  }

  if (symbol->kind != SYM_VARIABLE && symbol->kind != SYM_ARRAY) {
    snprintf(
      fail_msg,
      sizeof(fail_msg),
      "(%s) symbol “%s” is not a variable or array",
      fn_name,
      symbol_name
    );
    goto fail;
  }

  // Borrow the stable symbol-table name without allocating a string.
  // The reference is read-only and lasts until the symbol table is cleaned.
  size_t length = strlen(symbol->name);

  return_value = (Datum) {
    .kind = SYM_VARIABLE,
    .as.value = {
      .type = TYPE_STRING,
      .as.string = {
        .data = symbol->name,
        .length = length,
        .base = symbol->name,
        .immutable_ref = true,
        .nul_terminated = true,
        .hash_valid = interpreter->symbol_hash_cache_enabled,
        .name_hash = symbol->name_hash,
      },
    },
  };

  memory_shred(&interpreter->memory, symbol_name, sizeof(symbol_name));
  return return_value;

  fail:
    report_evaluation_failure(interpreter, fail_msg);
    memory_shred(&interpreter->memory, fail_msg, sizeof(fail_msg));
    memory_shred(&interpreter->memory, symbol_name, sizeof(symbol_name));
    return return_value;
}

// (reset "NAME") — Drop a scalar or array variable’s value without collecting memory.
Datum std_reset(Interpreter *interpreter, const Datum *args, size_t argc) {
  Datum return_value = { .kind = SYM_EMPTY };
  char fail_msg[ERR_MSG_SIZE] = {'\0'};
  const char fn_name[] = "reset";
  char symbol_name[SYMBOL_NAME_SIZE] = {'\0'};

  if (!validate_argc(interpreter, fn_name, &fail_msg, 1, argc)) return return_value;

  if (!get_variable_name(&args[0], &symbol_name)) {
    snprintf(fail_msg, sizeof(fail_msg), "(%s) invalid variable name", fn_name);
    goto fail;
  }

  Symbol *symbol = symbol_lookup_scoped_cached(
    interpreter,
    symbol_name,
    &args[0].as.value.as.string
  );
  if (symbol == NULL) {
    snprintf(fail_msg, sizeof(fail_msg), "(%s) variable “%s” is not defined", fn_name, symbol_name);
    goto fail;
  }

  if (symbol->kind != SYM_VARIABLE && symbol->kind != SYM_ARRAY) {
    snprintf(
      fail_msg,
      sizeof(fail_msg),
      "(%s) symbol “%s” is not a variable or array",
      fn_name,
      symbol_name
    );
    goto fail;
  }

  if (!validate_symbol_mutable(symbol, fn_name, &fail_msg)) goto fail;

  // Keep the symbol-table entry but drop its reference to any runtime data.
  // Memory is reclaimed only by a subsequent (gc) or evaluation cleanup.
  symbol->kind = SYM_VARIABLE;
  symbol->as.variable = (Value) { .type = TYPE_VOID };

  return_value = (Datum) { .kind = SYM_VARIABLE, .as.value = symbol->as.variable };
  return return_value;

  fail:
    report_evaluation_failure(interpreter, fail_msg);
    memory_shred(&interpreter->memory, fail_msg, sizeof(fail_msg));
    return return_value;
}

// (freeze "NAME") — Make any existing symbol immutable for this evaluation.
Datum std_freeze(Interpreter *interpreter, const Datum *args, size_t argc) {
  Datum return_value = { .kind = SYM_EMPTY };
  char fail_msg[ERR_MSG_SIZE] = {'\0'};
  const char fn_name[] = "freeze";
  char symbol_name[SYMBOL_NAME_SIZE] = {'\0'};

  if (!validate_argc(interpreter, fn_name, &fail_msg, 1, argc)) return return_value;

  if (!get_variable_name(&args[0], &symbol_name)) {
    snprintf(fail_msg, sizeof(fail_msg), "(%s) invalid symbol name", fn_name);
    goto fail;
  }

  Symbol *symbol = symbol_lookup_introspection_cached(
    interpreter,
    symbol_name,
    &args[0].as.value.as.string
  );
  if (symbol == NULL) {
    snprintf(fail_msg, sizeof(fail_msg), "(%s) symbol “%s” is not defined", fn_name, symbol_name);
    goto fail;
  }

  // Freezing an already frozen symbol is harmless.
  symbol->frozen = true;
  return return_value;

  fail:
    report_evaluation_failure(interpreter, fail_msg);
    memory_shred(&interpreter->memory, fail_msg, sizeof(fail_msg));
    return return_value;
}

// (is-frozen "NAME") — Return a u32 boolean for an existing symbol.
Datum std_is_frozen(Interpreter *interpreter, const Datum *args, size_t argc) {
  Datum return_value = { .kind = SYM_EMPTY };
  char fail_msg[ERR_MSG_SIZE] = {'\0'};
  const char fn_name[] = "is-frozen";
  char symbol_name[SYMBOL_NAME_SIZE] = {'\0'};

  if (!validate_argc(interpreter, fn_name, &fail_msg, 1, argc)) return return_value;

  if (!get_variable_name(&args[0], &symbol_name)) {
    snprintf(fail_msg, sizeof(fail_msg), "(%s) invalid symbol name", fn_name);
    goto fail;
  }

  Symbol *symbol = symbol_lookup_introspection_cached(
    interpreter,
    symbol_name,
    &args[0].as.value.as.string
  );
  if (symbol == NULL) {
    snprintf(fail_msg, sizeof(fail_msg), "(%s) symbol “%s” is not defined", fn_name, symbol_name);
    goto fail;
  }

  return (Datum) {
    .kind = SYM_VARIABLE,
    .as.value = { .type = TYPE_U32, .as.u32 = symbol->frozen ? 1u : 0u },
  };

  fail:
    report_evaluation_failure(interpreter, fail_msg);
    memory_shred(&interpreter->memory, fail_msg, sizeof(fail_msg));
    return return_value;
}

// (var) — Define a new variable, inferring its type from the initial value
static Datum std_var_impl(
  Interpreter *interpreter,
  const Datum *args,
  size_t argc,
  const char *fn_name
) {
  Datum return_value = { .kind = SYM_EMPTY };
  char fail_msg[ERR_MSG_SIZE] = {'\0'};
  char symbol_name[SYMBOL_NAME_SIZE] = {'\0'};

  if (!validate_argc(interpreter, fn_name, &fail_msg, 2, argc)) return return_value;

  if (!get_variable_name(&args[0], &symbol_name)) {
    snprintf(fail_msg, sizeof(fail_msg), "(%s) invalid variable name", fn_name);
    goto fail;
  }

  if (args[1].kind == SYM_ARRAY) {
    // Array variables own independent storage, just like string variables.
    // Copy the array value before defining its name so allocation failures
    // cannot leave a partially initialized symbol in the table.
    Array source = args[1].as.array;
    size_t element_size = 0;

    // Determine the size of one array element
    switch (source.element_type) {
      case TYPE_U32: element_size = sizeof(uint32_t); break;
      case TYPE_I32: element_size = sizeof(int32_t); break;
      case TYPE_F32: element_size = sizeof(float); break;
      case TYPE_STRING: element_size = sizeof(String); break;
      default:
        snprintf(
          fail_msg,
          sizeof(fail_msg),
          "(%s) unsupported array element type: %s",
          fn_name,
          show_ValueType(source.element_type)
        );
        goto fail;
    }

    if (source.length != 0 && source.data == NULL) {
      snprintf(fail_msg, sizeof(fail_msg), "(%s) invalid source array", fn_name);
      goto fail;
    }

    // Verify `(source.length * element_size) <= SIZE_MAX` without overflowing.
    // Zero-length array values are valid and retain their element type.
    if (source.length != 0 && element_size > (SIZE_MAX / (size_t)source.length)) {
      snprintf(fail_msg, sizeof(fail_msg), "(%s) array allocation size is too large", fn_name);
      goto fail;
    }

    // Avoid allocating the copy if the requested symbol name already exists.
    if (symbol_lookup_cached(
      interpreter,
      symbol_name,
      &args[0].as.value.as.string,
      EXPR_NONE,
      false
    ) != NULL) {
      snprintf(
        fail_msg,
        sizeof(fail_msg),
        "(%s) symbol “%s” is already defined",
        fn_name,
        symbol_name
      );
      goto fail;
    }

    if (source.immutable_ref) {
      Symbol *symbol = symbol_define(interpreter, symbol_name, SYM_ARRAY);
      if (symbol == NULL) {
        extract_error_message_from_symbol_define_error(interpreter, &fail_msg, symbol_name);
        goto fail;
      }
      symbol->as.array = source;
      return (Datum) { .kind = SYM_ARRAY, .as.array = source };
    }

    size_t size = (size_t)source.length * element_size;

    // allocate_runtime_data handles size == 0 by allocating one byte.
    void *data = allocate_runtime_data(interpreter, size);
    if (data == NULL) goto array_allocation_failed;

    // Also initialize the one allocated byte for empty arrays.
    memory_initialize(&interpreter->memory, data, size == 0 ? 1 : size);

    if (source.element_type == TYPE_STRING) {
      for (uint32_t i = 0; i < source.length; ++i) {
        String string = ((const String *)source.data)[i];

        // Validate the string before attempting to copy it.
        // NULL data is only valid for zero-length strings.
        if (string.length >= SIZE_MAX || (string.length != 0 && string.data == NULL)) {
          snprintf(fail_msg, sizeof(fail_msg), "(%s) invalid string array element", fn_name);
          goto fail;
        }

        // Preserve the zero-initialized empty-string representation.
        // It has no string buffer to copy, so no allocation is necessary.
        if (string.immutable_ref) {
          ((String *)data)[i] = string;
          continue;
        }
        if (string.data == NULL) continue;

        // +1 for the `\0` terminator, preserving embedded NUL bytes.
        char *string_data = allocate_runtime_data(interpreter, string.length + 1);
        if (string_data == NULL) goto array_allocation_failed;

        // Clone each string into independent runtime storage.
        if (string.length != 0) memcpy(string_data, string.data, string.length);
        string_data[string.length] = '\0';

        ((String *)data)[i] = (String) {
          .data = string_data,
          .length = string.length,
          .base = string_data,
          .immutable_ref = false,
          .nul_terminated = true,
        };
      }
    } else if (size != 0) {
      // Numeric arrays contain only raw scalar values.
      memcpy(data, source.data, size);
    }

    Symbol *symbol = symbol_define(interpreter, symbol_name, SYM_ARRAY);
    if (symbol == NULL) {
      extract_error_message_from_symbol_define_error(interpreter, &fail_msg, symbol_name);
      goto fail;
    }

    symbol->as.array = (Array) {
      .element_type = source.element_type,
      .length = source.length,
      .data = data,
      .base = data,
    };

    return_value = (Datum) { .kind = SYM_ARRAY, .as.array = symbol->as.array };
    return return_value;
  }

  if (args[1].kind != SYM_VARIABLE) {
    snprintf(
      fail_msg,
      sizeof(fail_msg),
      "(%s) expects a scalar or array value, got kind: %s",
      fn_name,
      show_SymbolKind(args[1].kind)
    );
    goto fail;
  }

  switch (args[1].as.value.type) {
    case TYPE_U32:
    case TYPE_I32:
    case TYPE_F32:
    case TYPE_STRING:
      break;
    default:
      report_unexpected_value_type(interpreter, fn_name, &fail_msg, args[1].as.value.type);
      return return_value;
  }

  Value value = args[1].as.value;

  if (value.type == TYPE_STRING) {
    String string = value.as.string;

    if (string.length == SIZE_MAX || (string.length != 0 && string.data == NULL)) {
      snprintf(fail_msg, sizeof(fail_msg), "(%s) invalid string value", fn_name);
      goto fail;
    }

    if (string.immutable_ref) goto define_scalar;

    // Mutable strings own independent writable storage.
    // Reserve one extra byte for a convenient '\0' terminator.
    char *data = allocate_runtime_data(interpreter, string.length + 1);
    if (data == NULL) {
      snprintf(fail_msg, sizeof(fail_msg), "(%s) runtime allocation failed", fn_name);
      goto fail;
    }

    if (string.length != 0) memcpy(data, string.data, string.length);
    data[string.length] = '\0';

    // A writable copy has different backing storage and must not inherit
    // the original allocation identity or trusted name hash.
    value.as.string = (String) {
      .data = data,
      .base = data,
      .length = string.length,
      .immutable_ref = false,
      .nul_terminated = true,
    };
  }

  define_scalar:
    // Important: Allocate the string before calling `symbol_define`, rather than
    // using that replacement verbatim after symbol creation. Otherwise an
    // allocation failure could leave a partially initialized symbol in the table.
    Symbol *symbol = symbol_define(interpreter, symbol_name, SYM_VARIABLE);

    if (symbol == NULL) {
      extract_error_message_from_symbol_define_error(interpreter, &fail_msg, symbol_name);
      goto fail;
    }

    symbol->as.variable = value;

    return_value = (Datum) { .kind = SYM_VARIABLE, .as.value = value };
    return return_value;

  array_allocation_failed:
    snprintf(
      fail_msg,
      sizeof(fail_msg),
      "(%s) runtime allocation failed (OOM or allocation capacity reached)",
      fn_name
    );
    goto fail;

  fail:
    report_evaluation_failure(interpreter, fail_msg);
    memory_shred(&interpreter->memory, fail_msg, sizeof(fail_msg));
    return return_value;
}

// (set) — Overwrite an existing variable
Datum std_set(Interpreter *interpreter, const Datum *args, size_t argc) {
  Datum return_value = { .kind = SYM_EMPTY };
  char fail_msg[ERR_MSG_SIZE] = {'\0'};
  const char fn_name[] = "set";
  char symbol_name[SYMBOL_NAME_SIZE] = {'\0'};

  // Stage small string-array updates on the C stack, avoiding a temporary
  // heap allocation in the common case. Larger arrays use one host allocation.
  // The destination is updated only after every element is ready.
  String staged_stack[8] = {0};
  String *staged_strings = staged_stack;
  size_t staged_size = 0;
  bool staged_heap_allocated = false;

  if (!validate_argc(interpreter, fn_name, &fail_msg, 2, argc)) return return_value;

  if (!get_variable_name(&args[0], &symbol_name)) {
    snprintf(fail_msg, sizeof(fail_msg), "(%s) invalid variable name", fn_name);
    goto fail;
  }

  if (args[1].kind == SYM_ARRAY) {
    Symbol *symbol = symbol_lookup_scoped_cached(
      interpreter,
      symbol_name,
      &args[0].as.value.as.string
    );

    if (symbol == NULL) {
      snprintf(
        fail_msg,
        sizeof(fail_msg),
        "(%s) variable “%s” is not defined",
        fn_name,
        symbol_name
      );
      goto fail;
    }

    if (!validate_symbol_mutable(symbol, fn_name, &fail_msg)) goto fail;

    if (symbol->kind != SYM_ARRAY) {
      snprintf(
        fail_msg,
        sizeof(fail_msg),
        "(%s) symbol “%s” is not an array, got kind: %s",
        fn_name,
        symbol_name,
        show_SymbolKind(symbol->kind)
      );
      goto fail;
    }

    Array destination = symbol->as.array;
    Array source = args[1].as.array;
    size_t element_size = 0;

    if (destination.immutable_ref) {
      snprintf(fail_msg, sizeof(fail_msg), "(%s) cannot modify an immutable array reference", fn_name);
      goto fail;
    }

    if (destination.element_type != source.element_type) {
      snprintf(
        fail_msg,
        sizeof(fail_msg),
        "(%s) array element type mismatch: expected %s, got %s",
        fn_name,
        show_ValueType(destination.element_type),
        show_ValueType(source.element_type)
      );
      goto fail;
    }

    // The destination keeps its original capacity and element type.
    if (source.length > destination.length) {
      snprintf(
        fail_msg,
        sizeof(fail_msg),
        "(%s) source array has %zu elements, destination has %zu",
        fn_name,
        (size_t)source.length,
        (size_t)destination.length
      );
      goto fail;
    }

    if (
      (destination.length != 0 && destination.data == NULL) ||
      (source.length != 0 && source.data == NULL)
    ) {
      snprintf(
        fail_msg,
        sizeof(fail_msg),
        "(%s) invalid source or destination array",
        fn_name
      );
      goto fail;
    }

    // Determine the size of an array element for copying and zero-filling.
    switch (destination.element_type) {
      case TYPE_U32: element_size = sizeof(uint32_t); break;
      case TYPE_I32: element_size = sizeof(int32_t); break;
      case TYPE_F32: element_size = sizeof(float); break;
      case TYPE_STRING: element_size = sizeof(String); break;
      default:
        snprintf(
          fail_msg,
          sizeof(fail_msg),
          "(%s) unsupported array element type: %s",
          fn_name,
          show_ValueType(destination.element_type)
        );
        goto fail;
    }

    // Verify `(destination.length * element_size) <= SIZE_MAX` without
    // overflowing. Since `source.length <= destination.length`, this also
    // guarantees the copied prefix and cleared remainder sizes fit.
    if (destination.length != 0 && element_size > (SIZE_MAX / (size_t)destination.length)) {
      snprintf(fail_msg, sizeof(fail_msg), "(%s) array size is too large", fn_name);
      goto fail;
    }

    // Assigning an array to itself does not require copying or allocating.
    if (source.data == destination.data && source.length == destination.length) {
      return_value = (Datum) { .kind = SYM_ARRAY, .as.array = symbol->as.array };
      return return_value;
    }

    if (destination.element_type == TYPE_STRING) {
      // Validate the entire source before allocating or modifying anything.
      // The source may itself refer to a portion of the destination array.
      for (uint32_t i = 0; i < source.length; ++i) {
        String string = ((const String *)source.data)[i];
        if (string.length == SIZE_MAX || (string.length != 0 && string.data == NULL)) {
          snprintf(fail_msg, sizeof(fail_msg), "(%s) invalid string array element", fn_name);
          goto fail;
        }
      }

      staged_size = (size_t)source.length * sizeof(*staged_strings);
      if (source.length > sizeof(staged_stack) / sizeof(*staged_stack)) {
        staged_strings = memory_allocate(&interpreter->memory, staged_size);
        if (staged_strings == NULL) goto array_allocation_failed;
        staged_heap_allocated = true;
        memory_initialize(&interpreter->memory, staged_strings, staged_size);
      }

      // Preserve immutable elements without copying their bytes. Mutable
      // elements get independent, tracked storage. Do not touch the target
      // until the whole replacement has been prepared successfully.
      for (uint32_t i = 0; i < source.length; ++i) {
        String string = ((const String *)source.data)[i];
        if (string.immutable_ref) {
          staged_strings[i] = string;
          continue;
        }
        if (string.data == NULL) continue;

        char *data = allocate_runtime_data(interpreter, string.length + 1);
        if (data == NULL) goto array_allocation_failed;
        if (string.length != 0) memcpy(data, string.data, string.length);
        data[string.length] = '\0';

        staged_strings[i] = (String) {
          .data = data,
          .length = string.length,
          .base = data,
          .immutable_ref = false,
          .nul_terminated = true,
        };
      }

      // Commit all descriptors at once. Staging also handles overlapping
      // source/destination ranges, while preserving the destination capacity.
      if (staged_size != 0) memcpy(destination.data, staged_strings, staged_size);
      size_t remaining = (size_t)(destination.length - source.length) * sizeof(String);
      if (remaining != 0)
        memory_reset(&interpreter->memory, (String *)destination.data + source.length, remaining);

      // Only temporary descriptors are wiped here; the string buffers belong
      // to the interpreter and remain reachable through the destination.
      if (staged_heap_allocated) {
        memory_shred(&interpreter->memory, staged_strings, staged_size);
        memory_deallocate(&interpreter->memory, staged_strings);
        staged_strings = staged_stack;
        staged_heap_allocated = false;
      }
      memory_shred(&interpreter->memory, staged_stack, sizeof(staged_stack));
    } else {
      size_t copied_size = (size_t)source.length * element_size;
      size_t remaining_size = (size_t)(destination.length - source.length) * element_size;

      // memmove handles assigning an array from its own storage.
      if (copied_size != 0) memmove(destination.data, source.data, copied_size);

      // Numeric array tails are zero-initialized, as with arr-new.
      if (remaining_size != 0)
        memory_reset(
          &interpreter->memory,
          (char *)destination.data + copied_size,
          remaining_size
        );
    }

    // The destination's element type, length, and storage pointer are unchanged.
    return_value = (Datum) { .kind = SYM_ARRAY, .as.array = symbol->as.array };
    return return_value;
  }

  if (args[1].kind != SYM_VARIABLE) {
    snprintf(
      fail_msg,
      sizeof(fail_msg),
      "(%s) expects a scalar or array value, got kind: %s",
      fn_name,
      show_SymbolKind(args[1].kind)
    );
    goto fail;
  }

  Symbol *symbol = symbol_lookup_scoped_cached(
    interpreter,
    symbol_name,
    &args[0].as.value.as.string
  );

  if (symbol == NULL) {
    snprintf(
      fail_msg,
      sizeof(fail_msg),
      "(%s) variable “%s” is not defined",
      fn_name,
      symbol_name
    );
    goto fail;
  }

  if (!validate_symbol_mutable(symbol, fn_name, &fail_msg)) goto fail;

  if (symbol->kind != SYM_VARIABLE) {
    snprintf(
      fail_msg,
      sizeof(fail_msg),
      "(%s) symbol “%s” is not a variable",
      fn_name,
      symbol_name
    );
    goto fail;
  }

  if (symbol->as.variable.type != args[1].as.value.type) {
    snprintf(
      fail_msg, sizeof(fail_msg),
      "(%s) variable type mismatch: expected %s, got %s",
      fn_name,
      show_ValueType(symbol->as.variable.type),
      show_ValueType(args[1].as.value.type)
    );
    goto fail;
  }

  switch (args[1].as.value.type) {
    case TYPE_U32:
    case TYPE_I32:
    case TYPE_F32:
    case TYPE_STRING:
      break;
    default:
      report_unexpected_value_type(interpreter, fn_name, &fail_msg, args[1].as.value.type);
      return return_value;
  }

  if (args[1].as.value.type == TYPE_STRING) {
    String destination = symbol->as.variable.as.string;
    String source = args[1].as.value.as.string;

    if (destination.immutable_ref) {
      snprintf(fail_msg, sizeof(fail_msg), "(%s) cannot modify an immutable string reference", fn_name);
      goto fail;
    }

    if (
      destination.data == NULL ||
      (source.length != 0 && source.data == NULL) ||
      source.length > destination.length
    ) {
      snprintf(fail_msg, sizeof(fail_msg), "(%s) invalid string or out-of-bounds write", fn_name);
      goto fail;
    }

    // Overwrite without changing the string length or allocating memory.
    // `memmove` is safe even if source and destination overlap.
    char *data = (char *)destination.data;
    if (source.length != 0) memmove(data, source.data, source.length);

    // Clear (`\0`-fill) any unused bytes after the new content.
    memory_reset(&interpreter->memory, data + source.length, destination.length - source.length);
  } else {
    symbol->as.variable = args[1].as.value;
  }

  return_value = (Datum) { .kind = SYM_VARIABLE, .as.value = symbol->as.variable };
  return return_value;

  array_allocation_failed:
    snprintf(
      fail_msg,
      sizeof(fail_msg),
      "(%s) runtime allocation failed (OOM or allocation capacity reached)",
      fn_name
    );
    goto fail;

  fail:
    if (staged_heap_allocated) {
      memory_shred(&interpreter->memory, staged_strings, staged_size);
      memory_deallocate(&interpreter->memory, staged_strings);
    }
    memory_shred(&interpreter->memory, staged_stack, sizeof(staged_stack));
    report_evaluation_failure(interpreter, fail_msg);
    memory_shred(&interpreter->memory, fail_msg, sizeof(fail_msg));
    return return_value;
}

// (override) and (rebind) — Replace an existing symbol with a scalar or array.
// (override) uses its exact stored name, while (rebind) resolves the nearest
// visible variable or array using the ordinary local-to-global scope rules.
static Datum std_override_impl(
  Interpreter *interpreter,
  const Datum *args,
  size_t argc,
  const char *fn_name,
  bool scoped
) {
  Datum return_value = { .kind = SYM_EMPTY };
  char fail_msg[ERR_MSG_SIZE] = {'\0'};
  char symbol_name[SYMBOL_NAME_SIZE] = {'\0'};

  if (!validate_argc(interpreter, fn_name, &fail_msg, 2, argc)) return return_value;

  if (!get_variable_name(&args[0], &symbol_name)) {
    snprintf(fail_msg, sizeof(fail_msg), "(%s) invalid variable name", fn_name);
    goto fail;
  }

  Symbol *symbol =
    scoped
      ? symbol_lookup_scoped_cached(
        interpreter,
        symbol_name,
        &args[0].as.value.as.string
      )
      : symbol_lookup_cached(
        interpreter,
        symbol_name,
        &args[0].as.value.as.string,
        EXPR_NONE,
        false
      );

  if (symbol == NULL) {
    snprintf(
      fail_msg,
      sizeof(fail_msg),
      "(%s) symbol “%s” is not defined",
      fn_name,
      symbol_name
    );
    goto fail;
  }

  // Match (var-ref) for scoped replacement: labels and native functions
  // cannot be referenced as variables, even though (override) accepts them.
  if (scoped && symbol->kind != SYM_VARIABLE && symbol->kind != SYM_ARRAY) {
    snprintf(
      fail_msg,
      sizeof(fail_msg),
      "(%s) symbol “%s” is not a variable or array",
      fn_name,
      symbol_name
    );
    goto fail;
  }

  if (!validate_symbol_mutable(symbol, fn_name, &fail_msg)) goto fail;

  if (args[1].kind == SYM_ARRAY) {
    Array source = args[1].as.array;
    size_t element_size = 0;

    // Determine the size of one array element, exactly as with `(var)`.
    switch (source.element_type) {
      case TYPE_U32: element_size = sizeof(uint32_t); break;
      case TYPE_I32: element_size = sizeof(int32_t); break;
      case TYPE_F32: element_size = sizeof(float); break;
      case TYPE_STRING: element_size = sizeof(String); break;
      default:
        snprintf(
          fail_msg,
          sizeof(fail_msg),
          "(%s) unsupported array element type: %s",
          fn_name,
          show_ValueType(source.element_type)
        );
        goto fail;
    }

    if (source.length != 0 && source.data == NULL) {
      snprintf(fail_msg, sizeof(fail_msg), "(%s) invalid source array", fn_name);
      goto fail;
    }

    // Verify `(source.length * element_size) <= SIZE_MAX` without overflowing.
    // Zero-length array values are valid and retain their element type.
    if (source.length != 0 && element_size > (SIZE_MAX / (size_t)source.length)) {
      snprintf(fail_msg, sizeof(fail_msg), "(%s) array allocation size is too large", fn_name);
      goto fail;
    }

    if (source.immutable_ref) {
      symbol->kind = SYM_ARRAY;
      symbol->as.array = source;
      return (Datum) { .kind = SYM_ARRAY, .as.array = source };
    }

    size_t size = (size_t)source.length * element_size;

    // Allocate and copy the replacement before touching the existing symbol.
    // Source and destination may refer to the same array, so allocating first
    // also makes `(override "NAME" NAME)` safe.
    void *data = allocate_runtime_data(interpreter, size);
    if (data == NULL) goto allocation_failed;

    // `allocate_runtime_data` allocates one byte for an empty array.
    memory_initialize(&interpreter->memory, data, size == 0 ? 1 : size);

    if (source.element_type == TYPE_STRING) {
      for (uint32_t i = 0; i < source.length; ++i) {
        String string = ((const String *)source.data)[i];

        // NULL data is valid only for a zero-initialized empty string.
        if (string.length >= SIZE_MAX || (string.length != 0 && string.data == NULL)) {
          snprintf(fail_msg, sizeof(fail_msg), "(%s) invalid string array element", fn_name);
          goto fail;
        }

        if (string.immutable_ref) {
          ((String *)data)[i] = string;
          continue;
        }
        if (string.data == NULL) continue;

        // Preserve embedded NUL bytes, and reserve +1 for the terminator.
        char *string_data = allocate_runtime_data(interpreter, string.length + 1);
        if (string_data == NULL) goto allocation_failed;

        if (string.length != 0) memcpy(string_data, string.data, string.length);
        string_data[string.length] = '\0';

        ((String *)data)[i] = (String) {
          .data = string_data,
          .length = string.length,
          .base = string_data,
          .immutable_ref = false,
          .nul_terminated = true,
        };
      }
    } else if (size != 0) {
      // Numeric arrays contain raw scalar values.
      memcpy(data, source.data, size);
    }

    // Commit the complete replacement. Old buffers remain runtime-tracked
    // until evaluation cleanup, so any evaluated aliases stay valid.
    symbol->kind = SYM_ARRAY;
    symbol->as.array = (Array) {
      .element_type = source.element_type,
      .length = source.length,
      .data = data,
      .base = data,
    };

    return_value = (Datum) { .kind = SYM_ARRAY, .as.array = symbol->as.array };
    return return_value;
  }

  if (args[1].kind != SYM_VARIABLE) {
    snprintf(
      fail_msg,
      sizeof(fail_msg),
      "(%s) expects a scalar or array value, got kind: %s",
      fn_name,
      show_SymbolKind(args[1].kind)
    );
    goto fail;
  }

  switch (args[1].as.value.type) {
    case TYPE_U32:
    case TYPE_I32:
    case TYPE_F32:
    case TYPE_STRING:
      break;
    default:
      snprintf(
        fail_msg,
        sizeof(fail_msg),
        "(%s) unsupported value type: %s",
        fn_name,
        show_ValueType(args[1].as.value.type)
      );
      goto fail;
  }

  Value value = args[1].as.value;

  if (value.type == TYPE_STRING) {
    String string = value.as.string;

    if (string.length >= SIZE_MAX || (string.length != 0 && string.data == NULL)) {
      snprintf(fail_msg, sizeof(fail_msg), "(%s) invalid string value", fn_name);
      goto fail;
    }

    if (string.immutable_ref) goto commit_scalar_override;

    // Mutable strings own independent writable storage and are NUL-terminated.
    // Copy before replacing the symbol so self-assignment stays safe.
    char *data = allocate_runtime_data(interpreter, string.length + 1);
    if (data == NULL) goto allocation_failed;

    if (string.length != 0) memcpy(data, string.data, string.length);
    data[string.length] = '\0';
    // A writable copy has different backing storage and must not inherit
    // the original allocation identity or trusted name hash.
    value.as.string = (String) {
      .data = data,
      .base = data,
      .length = string.length,
      .immutable_ref = false,
      .nul_terminated = true,
    };
  }

  commit_scalar_override:
  // The existing symbol may be a variable, array, label, or native function.
  // Its previous kind and storage do not restrict the new value.
  symbol->as.variable = value;
  symbol->kind = SYM_VARIABLE;

  return_value = (Datum) { .kind = SYM_VARIABLE, .as.value = value };
  return return_value;

  allocation_failed:
    snprintf(
      fail_msg,
      sizeof(fail_msg),
      "(%s) runtime allocation failed (OOM or allocation capacity reached)",
      fn_name
    );
    goto fail;

  fail:
    report_evaluation_failure(interpreter, fail_msg);
    memory_shred(&interpreter->memory, fail_msg, sizeof(fail_msg));
    return return_value;
}

Datum std_var(Interpreter *interpreter, const Datum *args, size_t argc) {
  return std_var_impl(interpreter, args, argc, "var");
}

Datum std_override(Interpreter *interpreter, const Datum *args, size_t argc) {
  return std_override_impl(interpreter, args, argc, "override", false);
}

// (rebind "NAME" VALUE) — Replace the nearest visible variable or array.
Datum std_rebind(Interpreter *interpreter, const Datum *args, size_t argc) {
  return std_override_impl(interpreter, args, argc, "rebind", true);
}

// (local) — Define or replace a variable in the current (do) scope.
Datum std_local(Interpreter *interpreter, const Datum *args, size_t argc) {
  Datum return_value = { .kind = SYM_EMPTY };
  char fail_msg[ERR_MSG_SIZE] = {'\0'};
  char name[SYMBOL_NAME_SIZE] = {'\0'};
  char local_name[SYMBOL_NAME_SIZE] = {'\0'};
  const char fn_name[] = "local";
  const size_t fixed_argc = 2;

  if (!validate_argc(interpreter, fn_name, &fail_msg, fixed_argc, argc)) return return_value;

  if (interpreter->local_scope == NULL) {
    snprintf(fail_msg, sizeof(fail_msg), "(%s) requires an active (do) scope", fn_name);
    goto fail;
  }

  if (
    !get_variable_name(&args[0], &name) ||
    !local_symbol_name(interpreter->local_scope->expression_index, name, &local_name)
  ) {
    snprintf(fail_msg, sizeof(fail_msg), "(%s) invalid or too long variable name", fn_name);
    goto fail;
  }

  Datum local_args[] = {
    {
      .kind = SYM_VARIABLE,
      .as.value = {
        .type = TYPE_STRING,
        .as.string = {
          .data = local_name,
          .length = strlen(local_name),
          .base = local_name,
          .immutable_ref = false,
          .nul_terminated = true,
        },
      },
    },
    args[1],
  };

  Symbol *symbol = symbol_lookup_cached(
    interpreter,
    name,
    &args[0].as.value.as.string,
    interpreter->local_scope->expression_index,
    false
  );

  return_value =
    (symbol == NULL)
      ? std_var_impl(interpreter, local_args, fixed_argc, fn_name)
      : std_override_impl(interpreter, local_args, fixed_argc, fn_name, false);

  if (interpreter->eval_outcome.kind != EVAL_OK) return return_value;

  symbol = symbol_lookup_cached(
    interpreter,
    name,
    &args[0].as.value.as.string,
    interpreter->local_scope->expression_index,
    false
  );
  if (symbol == NULL) {
    snprintf(
      fail_msg,
      sizeof(fail_msg),
      "(%s) local symbol “%s” is unexpectedly undefined",
      fn_name,
      local_name
    );
    goto fail;
  }

  register_local_symbol(interpreter, symbol);
  return return_value;

  fail:
    report_evaluation_failure(interpreter, fail_msg);
    memory_shred(&interpreter->memory, fail_msg, sizeof(fail_msg));
    return return_value;
}
