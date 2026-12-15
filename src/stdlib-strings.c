#include <string.h>

#include "stdlib-strings.h"
#include "stdlib-variables.h"
#include "stdlib-validation-utils.h"
#include "numeric-operations.h"
#include "symbol-error.h"
#include "symbol-print.h"
#include "evaluate.h"
#include "wipe-memory.h"

// (str) — Concatenate zero or more strings
Datum std_str(Interpreter *interpreter, const Datum *args, size_t argc) {
  Datum return_value = { .kind = SYM_EMPTY };
  char fail_msg[ERR_MSG_SIZE] = {'\0'};
  const char fn_name[] = "str";
  size_t length = 0;

  // Validate all arguments and calculate the resulting byte length.
  for (size_t i = 0; i < argc; ++i) {
    if (args[i].kind != SYM_VARIABLE || args[i].as.value.type != TYPE_STRING) {
      snprintf(fail_msg, sizeof(fail_msg), "(%s) all arguments must be strings", fn_name);
      goto fail;
    }

    String string = args[i].as.value.as.string;
    if (string.length != 0 && string.data == NULL) {
      snprintf(fail_msg, sizeof(fail_msg), "(%s) invalid string argument", fn_name);
      goto fail;
    }

    // -1 to account for the '\0' terminator
    if (string.length > SIZE_MAX - length - 1) {
      snprintf(fail_msg, sizeof(fail_msg), "(%s) resulting string is too large", fn_name);
      goto fail;
    }

    length += string.length;
  }

  // +1 for the '\0' terminator
  char *data = allocate_runtime_data(interpreter, length + 1);
  if (data == NULL) {
    snprintf(
      fail_msg,
      sizeof(fail_msg),
      "(%s) runtime allocation failed (OOM or allocation capacity reached)",
      fn_name
    );
    goto fail;
  }

  size_t offset = 0;
  for (size_t i = 0; i < argc; ++i) {
    String string = args[i].as.value.as.string;
    if (string.length != 0) {
      memcpy(data + offset, string.data, string.length);
      offset += string.length;
    }
  }

  // Convenience terminator; String.length remains authoritative.
  data[length] = '\0';

  return_value = (Datum) {
    .kind = SYM_VARIABLE,
    .as.value = {
      .type = TYPE_STRING,
      .as.string = {
        .data = data,
        .length = length,
        .base = data,
        .immutable_ref = false,
        .nul_terminated = true,
      },
    },
  };

  return return_value;

  fail:
    report_evaluation_failure(interpreter, fail_msg);
    memory_shred(&interpreter->memory, fail_msg, sizeof(fail_msg));
    return return_value;
}

// Validate a byte without narrowing it or performing an implicit conversion.
// Both runtime and parse-time string construction use this same rule.
bool check_str_from_chars_byte(const Datum *argument, char (*fail_msg)[ERR_MSG_SIZE]) {
  const char fn_name[] = "str-from-chars";
  if (argument->kind != SYM_VARIABLE || argument->as.value.type != TYPE_U32) {
    snprintf(*fail_msg, sizeof(*fail_msg), "(%s) all arguments must be u32 bytes", fn_name);
    return false;
  }
  if (argument->as.value.as.u32 > 255u) {
    snprintf(*fail_msg, sizeof(*fail_msg), "(%s) byte value is out of range (0–255)", fn_name);
    return false;
  }
  return true;
}

// (str-from-chars) — Construct a mutable string from zero or more u32 bytes
Datum std_str_from_chars(Interpreter *interpreter, const Datum *args, size_t argc) {
  Datum return_value = { .kind = SYM_EMPTY };
  char fail_msg[ERR_MSG_SIZE] = {'\0'};
  const char fn_name[] = "str-from-chars";

  // Validate every byte before allocating, so an invalid argument does not
  // consume a runtime allocation slot. Reserve room for the trailing NUL.
  if (argc == SIZE_MAX) {
    snprintf(fail_msg, sizeof(fail_msg), "(%s) resulting string is too large", fn_name);
    goto fail;
  }
  for (size_t i = 0; i < argc; ++i) {
    if (!check_str_from_chars_byte(&args[i], &fail_msg)) goto fail;
  }

  char *data = allocate_runtime_data(interpreter, argc + 1u); // +1 for `\0`.
  if (data == NULL) {
    snprintf(
      fail_msg,
      sizeof(fail_msg),
      "(%s) runtime allocation failed (OOM or allocation capacity reached)",
      fn_name
    );
    goto fail;
  }

  // Use unsigned bytes to preserve values above 127 on signed-char hosts.
  // Embedded NULs are ordinary content; only the extra byte is a terminator.
  unsigned char *bytes = (unsigned char *)data;
  for (size_t i = 0; i < argc; ++i) {
    bytes[i] = (unsigned char)args[i].as.value.as.u32;
  }
  data[argc] = '\0';

  return_value = (Datum) {
    .kind = SYM_VARIABLE,
    .as.value = {
      .type = TYPE_STRING,
      .as.string = {
        .data = data,
        .length = argc,
        .base = data,
        .immutable_ref = false,
        .nul_terminated = true,
      },
    },
  };
  return return_value;

  fail:
    report_evaluation_failure(interpreter, fail_msg);
    memory_shred(&interpreter->memory, fail_msg, sizeof(fail_msg));
    return return_value;
}

// (str-size) — Return the byte length of a string as u32
Datum calculate_str_size(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
) {
  Datum return_value = { .kind = SYM_EMPTY };
  const char fn_name[] = "str-size";

  if (!check_argc(fn_name, fail_msg, 1, argc)) return return_value;

  if (args[0].kind != SYM_VARIABLE || args[0].as.value.type != TYPE_STRING) {
    snprintf(*fail_msg, sizeof(*fail_msg), "(%s) expects a string", fn_name);
    goto fail;
  }

  String string = args[0].as.value.as.string;

  if (string.length != 0 && string.data == NULL) {
    snprintf(*fail_msg, sizeof(*fail_msg), "(%s) invalid string argument", fn_name);
    goto fail;
  }

  // String lengths are stored as size_t but returned as u32
  if (string.length > UINT32_MAX) {
    snprintf(*fail_msg, sizeof(*fail_msg), "(%s) string length exceeds u32 range", fn_name);
    goto fail;
  }

  return_value = (Datum) {
    .kind = SYM_VARIABLE,
    .as.value = { .type = TYPE_U32, .as.u32 = (uint32_t)string.length },
  };

  return return_value;

  fail:
    return return_value;
}

DEFINE_NUMERIC_RUNTIME_WRAPPER(str_size)

// (str-len) — Return the number of bytes before the first '\0' as u32
Datum calculate_str_len(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
) {
  Datum return_value = { .kind = SYM_EMPTY };
  const char fn_name[] = "str-len";

  if (!check_argc(fn_name, fail_msg, 1, argc)) return return_value;

  if (args[0].kind != SYM_VARIABLE || args[0].as.value.type != TYPE_STRING) {
    snprintf(*fail_msg, sizeof(*fail_msg), "(%s) expects a string", fn_name);
    goto fail;
  }

  String string = args[0].as.value.as.string;

  if (string.length != 0 && string.data == NULL) {
    snprintf(*fail_msg, sizeof(*fail_msg), "(%s) invalid string argument", fn_name);
    goto fail;
  }

  // If `\0` terminator is not found then for this string
  // (str-len) equals to (str-size).
  size_t length = string.length;

  // Find the first `\0` byte without reading beyond String.length.
  if (length != 0) {
    const char *terminator = memchr(string.data, '\0', length);
    if (terminator != NULL) length = (size_t)(terminator - string.data);
  }

  if (length > UINT32_MAX) {
    snprintf(*fail_msg, sizeof(*fail_msg), "(%s) string length exceeds u32 range", fn_name);
    goto fail;
  }

  return_value = (Datum) {
    .kind = SYM_VARIABLE,
    .as.value = { .type = TYPE_U32, .as.u32 = (uint32_t)length },
  };

  return return_value;

  fail:
    return return_value;
}

DEFINE_NUMERIC_RUNTIME_WRAPPER(str_len)

// (str-char) — Return a string byte at the specified index as u32
Datum calculate_str_char(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
) {
  Datum return_value = { .kind = SYM_EMPTY };
  const char fn_name[] = "str-char";

  if (argc != 1 && argc != 2) {
    snprintf(*fail_msg, sizeof(*fail_msg), "(%s) expects 1 or 2 arguments", fn_name);
    goto fail;
  }

  if (args[0].kind != SYM_VARIABLE || args[0].as.value.type != TYPE_STRING) {
    snprintf(*fail_msg, sizeof(*fail_msg), "(%s) expects a string as the first argument", fn_name);
    goto fail;
  }

  String string = args[0].as.value.as.string;
  uint32_t index = 0;

  if (argc == 1) {
    // The index can be omitted only for a single-byte string.
    if (string.length != 1) {
      snprintf(
        *fail_msg,
        sizeof(*fail_msg),
        "(%s) index is required unless string length is 1",
        fn_name
      );
      goto fail;
    }
  } else {
    if (args[1].kind != SYM_VARIABLE || args[1].as.value.type != TYPE_U32) {
      snprintf(
        *fail_msg,
        sizeof(*fail_msg),
        "(%s) expects a u32 index as the second argument",
        fn_name
      );
      goto fail;
    }

    index = args[1].as.value.as.u32;
  }

  // The index must point to a byte within String.length.
  if ((size_t)index >= string.length) {
    snprintf(*fail_msg, sizeof(*fail_msg), "(%s) string index is out of bounds", fn_name);
    goto fail;
  }

  if (string.data == NULL) {
    snprintf(*fail_msg, sizeof(*fail_msg), "(%s) invalid string argument", fn_name);
    goto fail;
  }

  // Convert to unsigned char so bytes from 128 to 255 stay positive.
  return_value = (Datum) {
    .kind = SYM_VARIABLE,
    .as.value = { .type = TYPE_U32, .as.u32 = (unsigned char)string.data[index] },
  };

  return return_value;

  fail:
    return return_value;
}

DEFINE_NUMERIC_RUNTIME_WRAPPER(str_char)

// (str-get) — Read a byte from a named string variable as u32
Datum std_str_get(Interpreter *interpreter, const Datum *args, size_t argc) {
  Datum return_value = { .kind = SYM_EMPTY };
  char fail_msg[ERR_MSG_SIZE] = {'\0'};
  const char fn_name[] = "str-get";
  char symbol_name[SYMBOL_NAME_SIZE] = {'\0'};

  if (!validate_argc(interpreter, fn_name, &fail_msg, 2, argc)) return return_value;

  if (!get_variable_name(&args[0], &symbol_name)) {
    snprintf(fail_msg, sizeof(fail_msg), "(%s) invalid variable name", fn_name);
    goto fail;
  }

  if (args[1].kind != SYM_VARIABLE || args[1].as.value.type != TYPE_U32) {
    snprintf(fail_msg, sizeof(fail_msg), "(%s) expects a u32 index", fn_name);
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

  if (symbol->kind != SYM_VARIABLE || symbol->as.variable.type != TYPE_STRING) {
    snprintf(
      fail_msg,
      sizeof(fail_msg),
      "(%s) symbol “%s” is not a string variable",
      fn_name,
      symbol_name
    );
    goto fail;
  }

  String string = symbol->as.variable.as.string;
  uint32_t index = args[1].as.value.as.u32;

  if ((size_t)index >= string.length) {
    snprintf(fail_msg, sizeof(fail_msg), "(%s) string index is out of bounds", fn_name);
    goto fail;
  }

  if (string.data == NULL) {
    snprintf(fail_msg, sizeof(fail_msg), "(%s) invalid string variable", fn_name);
    goto fail;
  }

  // Convert to unsigned char so bytes from 128 to 255 stay positive.
  return_value = (Datum) {
    .kind = SYM_VARIABLE,
    .as.value = { .type = TYPE_U32, .as.u32 = (unsigned char)string.data[index] },
  };

  return return_value;

  fail:
    report_evaluation_failure(interpreter, fail_msg);
    memory_shred(&interpreter->memory, fail_msg, sizeof(fail_msg));
    return return_value;
}

// A variadic write normally copies fragments directly. If a later fragment
// reads bytes overwritten by an earlier one, the write instead needs to
// preserve the original source bytes across all fragments.
typedef struct {
  unsigned char *data;
  size_t length;
  const Datum *fragments;
  size_t count;
} StringWrite;

// Return the source byte’s address, or NULL for a numeric byte argument.
// The caller has already checked fragment types, lengths, and write bounds.
static const unsigned char* string_write_source(
  const StringWrite *write,
  size_t index,
  unsigned char *byte
) {
  for (size_t i = 0; i < write->count; ++i) {
    const Value *value = &write->fragments[i].as.value;
    if (value->type == TYPE_U32) {
      if (index == 0) {
        *byte = (unsigned char)value->as.u32;
        return NULL;
      }
      index -= 1;
    } else {
      const String *string = &value->as.string;
      if (index < string->length) return (const unsigned char *)string->data + index;
      index -= string->length;
    }
  }
  // Unreachable for a validated write index.
  return NULL;
}

// A source within the write range is another byte that must retain its old
// value until all dependent destination bytes have been written. `SIZE_MAX`
// denotes an independent source (outside the range or a numeric byte).
static size_t string_write_parent(const StringWrite *write, size_t index) {
  unsigned char byte = 0;
  const unsigned char *source = string_write_source(write, index, &byte);
  uintptr_t start = (uintptr_t)write->data;
  uintptr_t address = (uintptr_t)source;
  if (source == NULL || address < start || (address - start) >= write->length) return SIZE_MAX;
  return (size_t)(address - start);
}

// Find a dependent destination byte at or after `first`. A contiguous source
// fragment can refer to a particular byte at most once, so scanning fragments
// in destination order also enumerates children in ascending index order.
// Integer addresses avoid relational pointer comparisons between allocations.
static size_t string_write_child(
  const StringWrite *write,
  size_t parent,
  size_t first,
  size_t excluded
) {
  uintptr_t address = (uintptr_t)(write->data + parent);
  size_t offset = 0;
  for (size_t i = 0; i < write->count; ++i) {
    const Value *value = &write->fragments[i].as.value;
    if (value->type == TYPE_U32) {
      offset += 1;
      continue;
    }
    const String *string = &value->as.string;
    uintptr_t start = (uintptr_t)string->data;
    if (address >= start && (address - start) < string->length) {
      size_t child = offset + (size_t)(address - start);
      if (child >= first && child != excluded) return child;
    }
    offset += string->length;
  }
  return SIZE_MAX;
}

static void string_write_byte(const StringWrite *write, size_t index) {
  unsigned char byte = 0;
  const unsigned char *source = string_write_source(write, index, &byte);
  write->data[index] = source == NULL ? byte : *source;
}

// Write a dependency tree in postorder: each byte’s dependents must consume
// its original value before the byte itself is overwritten. Parent links
// are implicit in the source fragments, allowing traversal without recursion
// or a stack proportional to the string length. For a cycle, exclude the
// incoming cycle edge and leave the root unchanged for the subsequent rotation.
static size_t string_write_tree(const StringWrite *write, size_t root, size_t excluded) {
  size_t count = 0;
  size_t current = root;
  size_t child = string_write_child(write, current, 0, excluded);
  while (true) {
    if (child != SIZE_MAX) {
      current = child;
      child = string_write_child(write, current, 0, SIZE_MAX);
      continue;
    }
    if (current == root) {
      if (excluded == SIZE_MAX) {
        string_write_byte(write, current);
        count += 1;
      }
      return count;
    }
    size_t parent = string_write_parent(write, current);
    string_write_byte(write, current);
    count += 1;
    // Resume at the next sibling after returning to the parent.
    child = string_write_child(
      write,
      parent,
      current + 1,
      parent == root ? excluded : SIZE_MAX
    );
    current = parent;
  }
}

// Each cycle is handled once, at its smallest index. Floyd’s cycle detection
// distinguishes cycle members from paths that merely lead into a cycle.
static bool string_write_cycle_leader(const StringWrite *write, size_t index) {
  size_t slow = index;
  size_t fast = index;
  do {
    slow = string_write_parent(write, slow);
    fast = string_write_parent(write, fast);
    if (slow == SIZE_MAX || fast == SIZE_MAX || slow < index || fast < index) return false;
    fast = string_write_parent(write, fast);
    if (fast == SIZE_MAX || fast < index) return false;
  } while (slow != fast);
  return slow == index;
}

// Resolve cross-fragment aliasing as an in-place parallel assignment. The
// dependency graph consists of trees ending at independent sources, or trees
// leading into cycles. Consume the trees first and rotate each cycle with a
// single saved byte. No heap allocation or variable-sized scratch buffer is
// needed, even for arbitrarily large string views.
static void write_overlapping_string_fragments(
  const MemoryState *memory,
  const StringWrite *write
) {
  size_t written = 0;
  for (size_t i = 0; i < write->length && written < write->length; ++i) {
    if (string_write_parent(write, i) == SIZE_MAX) {
      written += string_write_tree(write, i, SIZE_MAX);
    }
  }
  for (size_t i = 0; i < write->length && written < write->length; ++i) {
    if (!string_write_cycle_leader(write, i)) continue;

    // Find the cycle edge entering the leader so its dependent tree can
    // exclude that edge, just as the subsequent cycle members do.
    size_t previous = i;
    while (string_write_parent(write, previous) != i) {
      previous = string_write_parent(write, previous);
    }
    size_t current = i;
    unsigned char saved = write->data[i];
    do {
      written += string_write_tree(write, current, previous);
      size_t next = string_write_parent(write, current);
      write->data[current] = next == i ? saved : write->data[next];
      written += 1;
      previous = current;
      current = next;
    } while (current != i);
    memory_shred(memory, &saved, sizeof(saved));
  }
}

// (str-set) — Modify bytes in a named string variable without allocation
Datum std_str_set(Interpreter *interpreter, const Datum *args, size_t argc) {
  Datum return_value = { .kind = SYM_EMPTY };
  char fail_msg[ERR_MSG_SIZE] = {'\0'};
  const char fn_name[] = "str-set";
  char symbol_name[SYMBOL_NAME_SIZE] = {'\0'};

  if (argc < 2) {
    snprintf(fail_msg, sizeof(fail_msg), "(%s) expects at least 2 arguments", fn_name);
    goto fail;
  }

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

  if (!validate_symbol_mutable(symbol, fn_name, &fail_msg)) goto fail;

  if (symbol->kind != SYM_VARIABLE || symbol->as.variable.type != TYPE_STRING) {
    snprintf(
      fail_msg,
      sizeof(fail_msg),
      "(%s) symbol “%s” is not a string variable",
      fn_name,
      symbol_name
    );
    goto fail;
  }

  String destination = symbol->as.variable.as.string;

  if (destination.immutable_ref) {
    snprintf(
      fail_msg,
      sizeof(fail_msg),
      "(%s) cannot modify an immutable string reference",
      fn_name
    );
    goto fail;
  }

  if (destination.data == NULL) {
    snprintf(fail_msg, sizeof(fail_msg), "(%s) invalid string variable", fn_name);
    goto fail;
  }

  // The required second argument selects the overload. Only the indexed
  // form can omit all fragments; an empty full replacement zero-fills.
  bool indexed = false;
  size_t index = 0;
  size_t first = 1;
  if (args[1].kind == SYM_VARIABLE && args[1].as.value.type == TYPE_U32) {
    indexed = true;
    index = args[1].as.value.as.u32;
    first = 2;
  } else if (args[1].kind != SYM_VARIABLE || args[1].as.value.type != TYPE_STRING) {
    snprintf(
      fail_msg,
      sizeof(fail_msg),
      "(%s) expects a u32 index or string as the second argument",
      fn_name
    );
    goto fail;
  }
  if (index > destination.length) goto out_of_bounds;

  unsigned char *data = (unsigned char *)destination.data + index;
  size_t length = 0;
  bool overlapping = false;

  // Validate every fragment and its contribution to the total range before
  // changing any byte. Subtracting from remaining space avoids overflow.
  for (size_t i = first; i < argc; ++i) {
    if (args[i].kind == SYM_VARIABLE && args[i].as.value.type == TYPE_STRING) {
      String source = args[i].as.value.as.string;
      if (source.length != 0 && source.data == NULL) {
        snprintf(fail_msg, sizeof(fail_msg), "(%s) invalid source string", fn_name);
        goto fail;
      }
      if (source.length > (destination.length - index - length)) goto out_of_bounds;

      // A single memmove handles overlap within a fragment. Only a source
      // overlapping an earlier fragment’s destination needs special handling.
      if (source.length != 0 && length != 0) {
        uintptr_t start = (uintptr_t)data;
        uintptr_t address = (uintptr_t)source.data;
        if (
          (address >= start && (address - start) < length) ||
          (address < start && (start - address) < source.length)
        ) overlapping = true;
      }
      length += source.length;
    } else if (indexed && args[i].kind == SYM_VARIABLE && args[i].as.value.type == TYPE_U32) {
      if (args[i].as.value.as.u32 > 255) {
        snprintf(fail_msg, sizeof(fail_msg), "(%s) byte must be between 0 and 255", fn_name);
        goto fail;
      }
      if (length == (destination.length - index)) goto out_of_bounds;
      length += 1;
    } else {
      snprintf(
        fail_msg,
        sizeof(fail_msg),
        indexed
          ? "(%s) expects a u32 byte or string"
          : "(%s) expects only strings without an index",
        fn_name
      );
      goto fail;
    }
  }

  if (overlapping) {
    StringWrite write = {
      .data = data,
      .length = length,
      .fragments = args + first,
      .count = argc - first,
    };
    write_overlapping_string_fragments(&interpreter->memory, &write);
  } else {
    // The usual case needs only one pass over the already validated fragments.
    size_t offset = 0;
    for (size_t i = first; i < argc; ++i) {
      const Value *value = &args[i].as.value;
      if (value->type == TYPE_U32) {
        data[offset] = (unsigned char)value->as.u32;
        offset += 1;
      } else {
        String source = value->as.string;
        if (source.length != 0) memmove(data + offset, source.data, source.length);
        offset += source.length;
      }
    }
  }

  // A full replacement zero-fills only after all fragments have been copied,
  // since a source view may refer to bytes in the remaining destination tail.
  if (!indexed) memory_reset(&interpreter->memory, data + length, destination.length - length);

  // Return the modified string variable, like (set).
  return_value = (Datum) { .kind = SYM_VARIABLE, .as.value = symbol->as.variable };
  return return_value;

  out_of_bounds:
    snprintf(fail_msg, sizeof(fail_msg), "(%s) string write is out of bounds", fn_name);
    goto fail;

  fail:
    report_evaluation_failure(interpreter, fail_msg);
    memory_shred(&interpreter->memory, fail_msg, sizeof(fail_msg));
    return return_value;
}

// (str-new) — Define a new zero-initialized string variable with a fixed byte length
static Datum std_str_new_impl(
  Interpreter *interpreter,
  const Datum *args,
  size_t argc,
  bool is_local
) {
  Datum return_value = { .kind = SYM_EMPTY };
  char fail_msg[ERR_MSG_SIZE] = {'\0'};
  const char *fn_name = is_local ? "local-str-new" : "str-new";
  char symbol_name[SYMBOL_NAME_SIZE] = {'\0'};
  char local_name[SYMBOL_NAME_SIZE] = {'\0'};

  if (!validate_argc(interpreter, fn_name, &fail_msg, 2, argc)) return return_value;

  if (!get_variable_name(&args[0], &symbol_name)) {
    snprintf(fail_msg, sizeof(fail_msg), "(%s) invalid variable name", fn_name);
    goto fail;
  }

  if (is_local) {
    if (interpreter->local_scope == NULL) {
      snprintf(fail_msg, sizeof(fail_msg), "(%s) requires an active (do) scope", fn_name);
      goto fail;
    }

    if (!local_symbol_name(interpreter->local_scope->expression_index, symbol_name, &local_name)) {
      snprintf(fail_msg, sizeof(fail_msg), "(%s) variable name is too long", fn_name);
      goto fail;
    }
  }

  if (args[1].kind != SYM_VARIABLE || args[1].as.value.type != TYPE_U32) {
    snprintf(fail_msg, sizeof(fail_msg), "(%s) expects a u32 length", fn_name);
    goto fail;
  }

  // A local definition may replace an existing unfrozen local variable.
  Symbol *existing_symbol = symbol_lookup_cached(
    interpreter,
    symbol_name,
    &args[0].as.value.as.string,
    is_local ? interpreter->local_scope->expression_index : EXPR_NONE,
    false
  );
  // The remaining definition and diagnostic paths use the stored name.
  if (is_local) memcpy(symbol_name, local_name, strlen(local_name) + 1u);
  if (existing_symbol != NULL && !is_local) {
    snprintf(
      fail_msg,
      sizeof(fail_msg),
      "(%s) variable “%s” is already defined",
      fn_name,
      symbol_name
    );
    goto fail;
  }

  if (existing_symbol != NULL && !validate_symbol_mutable(existing_symbol, fn_name, &fail_msg))
    goto fail;

  size_t length = args[1].as.value.as.u32;

  // Reserve one additional byte for a convenience `\0` terminator.
  if (length == SIZE_MAX) {
    snprintf(fail_msg, sizeof(fail_msg), "(%s) resulting string is too large", fn_name);
    goto fail;
  }

  // Initialize the string and its extra NUL terminator in one allocation.
  char *data = allocate_initialized_runtime_data(interpreter, length + 1);
  if (data == NULL) {
    snprintf(
      fail_msg,
      sizeof(fail_msg),
      "(%s) runtime allocation failed (OOM or allocation capacity reached)",
      fn_name
    );
    goto fail;
  }

  // Allocate the string before defining its symbol, to avoid leaving
  // a partially initialized variable in case of an allocation failure.
  Symbol *symbol = existing_symbol;
  if (symbol == NULL) symbol = symbol_define(interpreter, symbol_name, SYM_VARIABLE);
  if (symbol == NULL) {
    extract_error_message_from_symbol_define_error(interpreter, &fail_msg, symbol_name);
    goto fail;
  }

  symbol->kind = SYM_VARIABLE;
  symbol->as.variable = (Value) {
    .type = TYPE_STRING,
    .as.string = {
      .data = data,
      .length = length,
      .base = data,
      .immutable_ref = false,
      .nul_terminated = true,
    },
  };
  if (is_local) register_local_symbol(interpreter, symbol);

  return_value = (Datum) {
    .kind = SYM_VARIABLE,
    .as.value = symbol->as.variable,
  };

  return return_value;

  fail:
    report_evaluation_failure(interpreter, fail_msg);
    memory_shred(&interpreter->memory, fail_msg, sizeof(fail_msg));
    return return_value;
}

Datum std_str_new(Interpreter *interpreter, const Datum *args, size_t argc) {
  return std_str_new_impl(interpreter, args, argc, false);
}

Datum std_local_str_new(Interpreter *interpreter, const Datum *args, size_t argc) {
  return std_str_new_impl(interpreter, args, argc, true);
}

// (str-resize) — Resize a named string variable, preserving its existing byte prefix
Datum std_str_resize(Interpreter *interpreter, const Datum *args, size_t argc) {
  Datum return_value = { .kind = SYM_EMPTY };
  char fail_msg[ERR_MSG_SIZE] = {'\0'};
  const char fn_name[] = "str-resize";
  char symbol_name[SYMBOL_NAME_SIZE] = {'\0'};

  if (!validate_argc(interpreter, fn_name, &fail_msg, 2, argc)) return return_value;

  if (!get_variable_name(&args[0], &symbol_name)) {
    snprintf(fail_msg, sizeof(fail_msg), "(%s) invalid variable name", fn_name);
    goto fail;
  }

  if (args[1].kind != SYM_VARIABLE) {
    snprintf(
      fail_msg,
      sizeof(fail_msg),
      "(%s) expects a u32 length, got kind: %s",
      fn_name,
      show_SymbolKind(args[1].kind)
    );
    goto fail;
  }
  if (args[1].as.value.type != TYPE_U32) {
    snprintf(
      fail_msg,
      sizeof(fail_msg),
      "(%s) expects a u32 length, got type: %s",
      fn_name,
      show_ValueType(args[1].as.value.type)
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
      "(%s) expects a string variable “%s”, got kind: %s",
      fn_name,
      symbol_name,
      show_SymbolKind(symbol->kind)
    );
    goto fail;
  }
  if (symbol->as.variable.type != TYPE_STRING) {
    snprintf(
      fail_msg,
      sizeof(fail_msg),
      "(%s) expects a string variable “%s”, got type: %s",
      fn_name,
      symbol_name,
      show_ValueType(symbol->as.variable.type)
    );
    goto fail;
  }

  String source = symbol->as.variable.as.string;
  size_t length = (size_t)args[1].as.value.as.u32;

  // String variables own NUL-terminated buffers, even when their length is zero.
  if (source.data == NULL || source.length >= SIZE_MAX) {
    snprintf(fail_msg, sizeof(fail_msg), "(%s) invalid string variable", fn_name);
    goto fail;
  }

  // Reserve one byte beyond `String::length` for the terminator without overflowing.
  if (length >= SIZE_MAX) {
    snprintf(fail_msg, sizeof(fail_msg), "(%s) resulting string is too large", fn_name);
    goto fail;
  }

  // An unchanged length does not require copying or allocating a new buffer.
  if (length == source.length) {
    return_value = (Datum) { .kind = SYM_VARIABLE, .as.value = symbol->as.variable };
    return return_value;
  }

  // Preserve only the bytes that fit into the new string. Use explicit lengths
  // rather than `strlen()` so embedded NUL bytes remain part of the string.
  size_t copy_length = source.length < length ? source.length : length;

  // Allocate a new buffer before changing the variable. On allocation failure,
  // its original data and length must stay unchanged.
  char *data = allocate_runtime_data(interpreter, length + 1);
  if (data == NULL) {
    snprintf(
      fail_msg,
      sizeof(fail_msg),
      "(%s) runtime allocation failed (OOM or allocation capacity reached)",
      fn_name
    );
    goto fail;
  }

  if (copy_length != 0) memcpy(data, source.data, copy_length);

  // Zero-fill the added bytes and the final terminator in one operation.
  // On shrinking, this writes only the terminator immediately after the prefix.
  memory_initialize(&interpreter->memory, data + copy_length, length - copy_length + 1);

  // The previous buffer remains tracked until evaluation cleanup, so other
  // already-evaluated values referring to it remain valid.
  symbol->as.variable.as.string = (String) {
    .data = data,
    .length = length,
    .base = data,
    .immutable_ref = false,
    .nul_terminated = true,
  };

  return_value = (Datum) { .kind = SYM_VARIABLE, .as.value = symbol->as.variable };
  return return_value;

  fail:
    report_evaluation_failure(interpreter, fail_msg);
    memory_shred(&interpreter->memory, fail_msg, sizeof(fail_msg));
    return return_value;
}

// (str-slice), (str-take), (str-drop) — Borrow a read-only view of a byte range
typedef enum {
  STR_RANGE_SLICE,
  STR_RANGE_TAKE,
  STR_RANGE_DROP,
} StringRangeOperation;

static Datum calculate_str_range(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE],
  const char *fn_name,
  StringRangeOperation operation
) {
  Datum return_value = { .kind = SYM_EMPTY };

  size_t expected_argc = operation == STR_RANGE_SLICE ? 3 : 2;
  if (!check_argc(fn_name, fail_msg, expected_argc, argc))
    return return_value;

  if (args[0].kind != SYM_VARIABLE || args[0].as.value.type != TYPE_STRING) {
    snprintf(*fail_msg, sizeof(*fail_msg), "(%s) expects a string as the first argument", fn_name);
    goto fail;
  }

  String source = args[0].as.value.as.string;
  if (source.length != 0 && source.data == NULL) {
    snprintf(*fail_msg, sizeof(*fail_msg), "(%s) invalid source string", fn_name);
    goto fail;
  }

  if (args[1].kind != SYM_VARIABLE || args[1].as.value.type != TYPE_U32) {
    snprintf(
      *fail_msg,
      sizeof(*fail_msg),
      "(%s) expects a u32 %s",
      fn_name,
      operation == STR_RANGE_SLICE ? "starting index" : "byte count"
    );
    goto fail;
  }

  size_t from = 0;
  size_t length = 0;
  size_t n = args[1].as.value.as.u32;

  switch (operation) {
    case STR_RANGE_SLICE:
      if (args[2].kind != SYM_VARIABLE || args[2].as.value.type != TYPE_U32) {
        snprintf(*fail_msg, sizeof(*fail_msg), "(%s) expects a u32 length", fn_name);
        goto fail;
      }
      from = n;
      length = args[2].as.value.as.u32;
      break;
    case STR_RANGE_TAKE:
      length = n;
      break;
    case STR_RANGE_DROP:
      from = n;
      // Check before subtracting to prevent unsigned underflow.
      if (from > source.length) goto out_of_bounds;
      length = source.length - from;
      break;
  }

  // Validate the entire range without overflowing `from + length`.
  if (from > source.length || length > (source.length - from)) goto out_of_bounds;

  // A view retains the original backing pointer, even when its visible data
  // begins inside that allocation. GC uses `base` to preserve runtime storage.
  // An unallocated empty string has no backing data to retain.
  if (source.data != NULL && source.base == NULL) {
    snprintf(*fail_msg, sizeof(*fail_msg), "(%s) invalid source backing storage", fn_name);
    goto fail;
  }

  // Pointer arithmetic is valid through the end of the source, including
  // an empty range at its end. Never perform arithmetic on a NULL pointer.
  const char *data = source.data == NULL ? NULL : (source.data + from);

  // Only a view reaching the source’s logical end can inherit its known
  // terminator. A prefix or middle slice must not assume `data[length]` is NUL.
  bool nul_terminated = (
    data != NULL &&
    source.nul_terminated &&
    length == (source.length - from)
  );

  return_value = (Datum) {
    .kind = SYM_VARIABLE,
    .as.value = {
      .type = TYPE_STRING,
      .as.string = {
        .data = data,
        .length = length,
        .base = source.base,
        .immutable_ref = true,
        .nul_terminated = nul_terminated,
      },
    },
  };

  return return_value;

  out_of_bounds:
    snprintf(*fail_msg, sizeof(*fail_msg), "(%s) requested range is out of bounds", fn_name);
    goto fail;

  fail:
    return return_value;
}

// The shared calculations only borrow the source bytes. Runtime can return
// these views directly, while the parse-time evaluator must copy their bytes
// before releasing the operands that own them.
Datum calculate_str_slice(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
) {
  return calculate_str_range(args, argc, fail_msg, "str-slice", STR_RANGE_SLICE);
}

Datum calculate_str_take(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
) {
  return calculate_str_range(args, argc, fail_msg, "str-take", STR_RANGE_TAKE);
}

Datum calculate_str_drop(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
) {
  return calculate_str_range(args, argc, fail_msg, "str-drop", STR_RANGE_DROP);
}

// The calculation wrapper also works for borrowed string views: it reports
// failures and wipes the diagnostic without altering successful results.
DEFINE_NUMERIC_RUNTIME_WRAPPER(str_slice)
DEFINE_NUMERIC_RUNTIME_WRAPPER(str_take)
DEFINE_NUMERIC_RUNTIME_WRAPPER(str_drop)
