#include <stdint.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#include "number.h"
#include "parse-cli-args.h"
#include "wipe-memory.h"

// Report command-line arguments parsing error
static CliParseStatus cli_error(char *error, size_t error_size, const char *format, ...) {
  if (error != NULL && error_size > 0) {
    va_list args;
    va_start(args, format);
    vsnprintf(error, error_size, format, args);
    va_end(args);
  }
  return CLI_PARSE_ERROR;
}

// Validate the name of a CLI-defined variable or array.
static bool valid_symbol_name(const char *name) {
  size_t length = strlen(name);
  // `empty` is a language literal, not a symbol in Lispico’s symbol table.
  return length > 0 && length < SYMBOL_NAME_SIZE && strcmp(name, "empty") != 0;
}

// Find a definition made earlier on the command line.
static CliDefinition* find_definition(CliOptions *options, const char *name) {
  for (size_t i = 0; i < options->definition_count; ++i)
    if (strcmp(options->definitions[i].name, name) == 0)
      return &options->definitions[i];
  return NULL;
}

// Allocate space for the maximum possible number of CLI definitions once.
// Each definition consumes at least 3 arguments; `--freeze` and `--arr-set`
// only modify definitions that were already encountered.
static CliParseStatus add_definition(
  CliOptions *options,
  int argc,
  const char *name,
  SymbolKind kind,
  CliDefinition **result,
  char *error,
  size_t error_size
) {
  if (!valid_symbol_name(name))
    return cli_error(error, error_size, "invalid command-line definition name “%s”", name);

  if (find_definition(options, name) != NULL)
    return cli_error(error, error_size, "variable “%s” specified more than once", name);

  // Allocate definitions array if not allocated yet
  if (options->definitions == NULL) {
    // Reserve enough slots for the maximum possible number of CLI definitions.
    //
    // Exclude `argv[0]`, which contains the executable name.
    // Each `--var NAME TYPE:VALUE` definition consumes exactly 3 arguments.
    // Array definitions consume at least 4 arguments:
    //   `--arr NAME TYPE COUNT VALUE…`
    //   `--arr-new NAME TYPE LENGTH`
    //
    // For example, with `argc == 7`:
    //   lispico --var x u32:1 --var y u32:2  // 2 definitions, capacity 2
    //   lispico --arr x u32 2 10 20          // 1 definition, capacity 2
    //
    // `--arr-set` and `--freeze` modify existing definitions, so they don’t
    // require additional slots. Dividing by 3 gives a safe upper bound,
    // although some allocated slots may remain unused.
    options->definition_capacity = ((size_t)argc - 1u) / 3u;

    if (options->definition_capacity > (SIZE_MAX / sizeof(CliDefinition)))
      return cli_error(error, error_size, "too many command-line definitions");

    options->definitions = calloc(options->definition_capacity, sizeof(CliDefinition));
    if (options->definitions == NULL)
      return cli_error(error, error_size, "unable to allocate command-line definitions");
  }

  if (options->definition_count >= options->definition_capacity)
    return cli_error(error, error_size, "too many command-line definitions");

  // Definition memory is preallocated, just initialize it.
  CliDefinition *definition = &options->definitions[options->definition_count];
  *definition = (CliDefinition) { .name = name, .kind = kind };
  options->definition_count++;
  *result = definition;
  return CLI_PARSE_OK;
}

// Parse a type name used by `--arr` and `--arr-new`.
static bool parse_value_type(const char *text, size_t length, ValueType *type) {
  if (length == 3 && strncmp(text, "u32", length) == 0) *type = TYPE_U32;
  else if (length == 3 && strncmp(text, "i32", length) == 0) *type = TYPE_I32;
  else if (length == 3 && strncmp(text, "f32", length) == 0) *type = TYPE_F32;
  else if (length == 1 && strncmp(text, "s", length) == 0) *type = TYPE_STRING;
  else return false;
  return true;
}

// Convert one raw argument using the requested type. String data stays borrowed
// from `argv` until the evaluator settings callback copies it.
static bool parse_cli_value(ValueType type, const char *text, Value *value) {
  *value = (Value) { .type = type };

  if (type == TYPE_STRING) {
    value->as.string = (String) {
      .data = text,
      .length = strlen(text),
      .base = text,
      .immutable_ref = false,
      .nul_terminated = true,
    };
    return true;
  }

  if (strcmp(text, "true") == 0 || strcmp(text, "false") == 0) {
    bool truth = (strcmp(text, "true") == 0);
    switch (type) {
      case TYPE_U32: value->as.u32 = truth ? 1u : 0u; return true;
      case TYPE_I32: value->as.i32 = truth ? 1 : 0; return true;
      case TYPE_F32: value->as.f32 = truth ? 1.0f : 0.0f; return true;
      default: return false;
    }
  }

  return (
    parse_number_text((String) {
      .data = text,
      .length = strlen(text),
      .base = text,
      .immutable_ref = false,
      .nul_terminated = true,
    }, type, value)
    == NUMBER_PARSE_OK
  );
}

// `-DNAME` defaults to `u32:1`. A typed value uses the same scalar parser as
// `--var`, plus the parse-time-only name type. The name is copied because an
// assignment splits it at `=`; value text continues to borrow `argv`.
static CliParseStatus add_compile_time_definition(
  CliOptions *options,
  const char *argument,
  char *error,
  size_t error_size
) {
  const char *equals = strchr(argument, '=');
  size_t length = equals != NULL ? (size_t)(equals - argument) : strlen(argument);
  if (length == 0)
    return cli_error(error, error_size, "parse-time flag name must be nonempty");
  if (argument[0] == '-')
    return cli_error(error, error_size, "parse-time flag name cannot start with a dash");

  ParseTimeValue literal = {
    .kind = EXPR_U32,
    .data = 1u,
    .text = "1",
    .text_length = 1u,
  };
  if (equals != NULL) {
    const char *type = equals + 1u; // Skip the `=` separating the name and type.
    const char *colon = strchr(type, ':');
    if (colon == NULL)
      return cli_error(error, error_size, "parse-time value requires TYPE:VALUE");
    size_t type_length = (size_t)(colon - type);
    const char *text = colon + 1u; // Skip the `:` separating the type and value.
    literal.text = text;
    literal.text_length = strlen(text);
    if (type_length == 4u && strncmp(type, "name", type_length) == 0) {
      // Match the name validation of `(type name …)`, including the
      // symbol key’s maximum length (one byte is reserved for its NUL).
      if (literal.text_length == 0 || literal.text_length >= SYMBOL_NAME_SIZE)
        return cli_error(error, error_size, "invalid parse-time name value");
      literal.kind = EXPR_NAME;
    } else {
      ValueType target;
      if (!parse_value_type(type, type_length, &target))
        return cli_error(error, error_size, "invalid parse-time value type");
      Value value;
      if (!parse_cli_value(target, text, &value))
        return cli_error(error, error_size, "invalid parse-time value");
      switch (target) {
        case TYPE_U32:
          literal.kind = EXPR_U32;
          literal.data = value.as.u32;
          break;
        case TYPE_I32:
          literal.kind = EXPR_I32;
          memcpy(&literal.data, &value.as.i32, sizeof(literal.data));
          break;
        case TYPE_F32:
          literal.kind = EXPR_F32;
          memcpy(&literal.data, &value.as.f32, sizeof(literal.data));
          break;
        case TYPE_STRING:
          literal.kind = EXPR_STRING;
          break;
        default:
          return cli_error(error, error_size, "invalid parse-time value type");
      }
      // The scalar CLI parser also accepts true/false as numeric aliases.
      // Store their numeric spelling, rather than a runtime symbol name.
      if (target != TYPE_STRING && (strcmp(text, "true") == 0 || strcmp(text, "false") == 0)) {
        literal.text = strcmp(text, "true") == 0 ? "1" : "0";
        literal.text_length = 1u;
      }
    }
  }

  // The last CLI definition wins, including replacing a value with a flag.
  for (
    ParseTimeDefinition *existing = options->compile_time_definitions;
    existing != NULL;
    existing = existing->next
  ) {
    if (strlen(existing->name) == length && memcmp(existing->name, argument, length) == 0) {
      existing->value = literal;
      return CLI_PARSE_OK;
    }
  }

  // Store the NUL-terminated name immediately after the node. +1 for `\0`.
  if (length > (SIZE_MAX - sizeof(ParseTimeDefinition) - 1u))
    return cli_error(error, error_size, "parse-time definition name is too long");
  ParseTimeDefinition *definition = malloc(sizeof(*definition) + length + 1u);
  if (definition == NULL)
    return cli_error(error, error_size, "unable to allocate parse-time definition");
  char *name = (char *)(definition + 1); // The inline name starts after the node.
  memcpy(name, argument, length);
  name[length] = '\0';
  *definition = (ParseTimeDefinition) {
    .name = name,
    .value = literal,
  };

  if (options->compile_time_definitions_tail == NULL)
    options->compile_time_definitions = definition;
  else
    options->compile_time_definitions_tail->next = definition;
  options->compile_time_definitions_tail = definition;
  return CLI_PARSE_OK;
}

// Parse unsigned decimal array lengths and indices without accepting signs,
// whitespace, separators, or overflow.
static bool parse_array_index(const char *text, uint32_t *result) {
  if (text[0] == '\0') return false;

  uint32_t number = 0;
  for (size_t i = 0; text[i] != '\0'; ++i) {
    if (text[i] < '0' || text[i] > '9') return false;
    uint32_t digit = (uint32_t)(text[i] - '0');
    if (number > ((UINT32_MAX - digit) / 10u)) return false;
    number = (number * 10u) + digit;
  }

  *result = number;
  return true;
}

// Element storage is temporarily owned by `CliOptions` during argument parsing.
static size_t array_element_size(ValueType type) {
  switch (type) {
    case TYPE_U32: return sizeof(uint32_t);
    case TYPE_I32: return sizeof(int32_t);
    case TYPE_F32: return sizeof(float);
    case TYPE_STRING: return sizeof(String);
    default: return 0;
  }
}

static void set_array_element(Array *array, uint32_t index, Value value) {
  switch (array->element_type) {
    case TYPE_U32: ((uint32_t *)array->data)[index] = value.as.u32; break;
    case TYPE_I32: ((int32_t *)array->data)[index] = value.as.i32; break;
    case TYPE_F32: ((float *)array->data)[index] = value.as.f32; break;
    case TYPE_STRING: ((String *)array->data)[index] = value.as.string; break;
    default: break;
  }
}

// Define a scalar from `--var NAME TYPE:VALUE`.
static CliParseStatus parse_variable(
  CliOptions *options,
  int argc,
  const char *name,
  const char *specification,
  char *error,
  size_t error_size
) {
  const char *separator = strchr(specification, ':');
  if (separator == NULL)
    return cli_error(error, error_size, "variable “%s” requires TYPE:VALUE", name);

  size_t prefix_size = (size_t)(separator - specification);
  const char *contents = separator + 1; // +1 to skip `:` separator
  ValueType type = TYPE_VOID;
  if (!parse_value_type(specification, prefix_size, &type))
    return cli_error(error, error_size, "variable “%s” has an unsupported type", name);

  Value value = {0};
  if (!parse_cli_value(type, contents, &value))
    return cli_error(
      error,
      error_size,
      "variable “%s” has an invalid or out-of-range numeric value",
      name
    );

  CliDefinition *definition = NULL;
  CliParseStatus status = add_definition(
    options,
    argc,
    name,
    SYM_VARIABLE,
    &definition,
    error,
    error_size
  );
  if (status != CLI_PARSE_OK) return status;
  definition->as.value = value;
  return CLI_PARSE_OK;
}

// Create either a fully populated `--arr` or a zero-initialized `--arr-new`.
static CliParseStatus parse_array(
  CliOptions *options,
  int argc,
  char *const argv[],
  int values_start,

  const char *name,
  const char *type_text,
  const char *arr_length_text,

  // true — `--arr foo u32 3 1 2 3` (values `1` `2` `3` are provided right away)
  // false — `--arr-new foo u32 3`
  bool with_values,

  char *error,
  size_t error_size
) {
  // Parse array type
  ValueType type = TYPE_VOID;
  if (!parse_value_type(type_text, strlen(type_text), &type))
    return cli_error(error, error_size, "array “%s” has an unsupported element type", name);

  // Parse array length
  uint32_t length = 0;
  if (!parse_array_index(arr_length_text, &length))
    return cli_error(error, error_size, "array “%s” has an invalid length", name);

  // Not enough arguments input for this array definition
  if (with_values && length > (uint32_t)(argc - values_start))
    return cli_error(
      error,
      error_size,
      "array “%s” has fewer elements than its declared length",
      name
    );

  // Figure out the byte size per array element needed for the parsed array element type
  size_t element_size = array_element_size(type);
  if (length != 0 && element_size > (SIZE_MAX / (size_t)length))
    return cli_error(error, error_size, "array “%s” is too large", name);

  CliDefinition *definition = NULL;
  CliParseStatus status = add_definition(
    options,
    argc,
    name,
    SYM_ARRAY,
    &definition,
    error,
    error_size
  );
  if (status != CLI_PARSE_OK) return status;

  // Allocate array items memory.
  // Allocate one byte even for empty arrays, matching `(arr-new)` behavior.
  void *data = calloc(length == 0 ? 1u : (size_t)length, length == 0 ? 1u : element_size);
  if (data == NULL) return cli_error(error, error_size, "unable to allocate array “%s”", name);

  definition->as.array = (Array) {
    .element_type = type,
    .length = length,
    .data = data,
    .base = data,
  };

  // If values are provided right away (it is `--arr …` and not `--arr-new …`)
  // then fill the allocated array with them.
  if (with_values) {
    for (uint32_t i = 0; i < length; ++i) {
      Value value = {0};
      if (!parse_cli_value(type, argv[values_start + (int)i], &value)) {
        return cli_error(
          error,
          error_size,
          "array “%s” has an invalid or out-of-range element at index %u",
          name,
          i
        );
      }
      set_array_element(&definition->as.array, i, value);
    }
  }

  return CLI_PARSE_OK;
}

// Modify an element of a previously declared, unfrozen CLI array.
//
// `--arr-set …`
static CliParseStatus parse_array_set(
  CliOptions *options,
  const char *name,
  const char *index_text,
  const char *value_text,
  char *error,
  size_t error_size
) {
  CliDefinition *definition = find_definition(options, name);

  // Array must be already defined and not frozen at this point
  if (definition == NULL || definition->kind != SYM_ARRAY)
    return cli_error(error, error_size, "array “%s” was not previously defined", name);
  if (definition->frozen)
    return cli_error(error, error_size, "array “%s” is frozen", name);

  // The modified array item index must be within array’s length
  uint32_t index = 0;
  if (!parse_array_index(index_text, &index) || index >= definition->as.array.length)
    return cli_error(error, error_size, "array “%s” index is out of bounds", name);

  // Parse the provided value (strings are taken as-is, numerics need parsing)
  Value value = {0};
  if (!parse_cli_value(definition->as.array.element_type, value_text, &value))
    return cli_error(error, error_size, "array “%s” has an invalid element value", name);

  set_array_element(&definition->as.array, index, value);
  return CLI_PARSE_OK;
}

// Parse `--source-file` / `-s` or positional source file path
static CliParseStatus set_source_file(
  CliOptions *options,
  bool *source_specified,
  const char *path,
  char *error,
  size_t error_size
) {
  if (path == NULL || path[0] == '\0')
    return cli_error(error, error_size, "source file path cannot be empty");
  if (*source_specified)
    return cli_error(error, error_size, "source file specified more than once");
  options->source_file = strcmp(path, "-") == 0 ? "/dev/stdin" : path;
  *source_specified = true;
  return CLI_PARSE_OK;
}

// Parse the complete command-line argument vector in a single pass.
//
// Iterate over `argv` starting at index 1, skipping the executable name.
// Recognized options are processed immediately, and the loop continues
// with the next argument.
//
// Options requiring values consume additional `argv` elements by advancing
// the loop index. Short-option groups are processed character by character.
//
// A standalone `--` terminates option parsing. Everything following it
// is left untouched and its starting index is recorded in `raw_args_start`.
//
// Store the parsed source path, flags, raw argument offset, and CLI definitions
// in `options`. Definitions can be modified or frozen only after declaration.
// The original `argc` and `argv` remain unchanged.
//
// Returns:
// - `CLI_PARSE_OK` — All arguments processed, or `--` encountered.
// - `CLI_PARSE_HELP` — Help requested; no evaluation should be performed.
// - `CLI_PARSE_ERROR` — Invalid arguments; details written to `error`.
CliParseStatus parse_cli_args(
  int argc,
  char *const argv[],
  CliOptions *options,
  char *error,
  size_t error_size
) {
  if (options == NULL || argc < 0 || (argc > 0 && argv == NULL))
    return cli_error(error, error_size, "invalid command-line parser arguments");

  *options = (CliOptions) {
    .source_file = "/dev/stdin",
    .expression_initial_capacity = EXPR_CAPACITY,
    .expression_max_capacity = EXPR_MAX_CAPACITY,
    .expression_allocation_initial_capacity = EXPR_ALLOCATION_CAPACITY,
    .expression_allocation_max_capacity = EXPR_ALLOCATION_MAX_CAPACITY,
    .with_source_map = true,
    .symbol_hash_cache = true,
    .symbol_index_cache = true,
    .source_context_before = 3u,
    .raw_args_start = argc,
  };

  if (error != NULL && error_size > 0) error[0] = '\0';
  bool source_specified = false;

  for (int i = 1; i < argc; ++i) {
    const char *arg = argv[i];

    // No further parsing is performed after meeting the raw arguments separator
    if (strcmp(arg, "--") == 0) {
      options->raw_args_start = i + 1; // +1 to exclude the `--` separator
      break;
    }

    // Help is requested, no more parsing needed
    if (strcmp(arg, "--help") == 0) return CLI_PARSE_HELP;

    // Parse-time definitions do not create any runtime variables or arrays.
    if (strcmp(arg, "-D") == 0 || strcmp(arg, "--define") == 0) {
      if ((i + 1) >= argc || strcmp(argv[i + 1], "--") == 0)
        return cli_error(error, error_size, "option “%s” requires a flag name", arg);
      i++;
      CliParseStatus status = add_compile_time_definition(options, argv[i], error, error_size);
      if (status != CLI_PARSE_OK) return status;
      continue;
    }
    if (strncmp(arg, "-D", 2) == 0 && arg[2] != '\0') {
      CliParseStatus status = add_compile_time_definition(options, arg + 2, error, error_size);
      if (status != CLI_PARSE_OK) return status;
      continue;
    }
    const char define_prefix[] = "--define=";
    // -1 to exclude `\0` implicitly coming from the C string literal.
    if (strncmp(arg, define_prefix, sizeof(define_prefix) - 1u) == 0) {
      CliParseStatus status = add_compile_time_definition(
        options,
        arg + sizeof(define_prefix) - 1u,
        error,
        error_size
      );
      if (status != CLI_PARSE_OK) return status;
      continue;
    }

    if (strcmp(arg, "--debug-expressions") == 0) {
      options->debug_expressions = true;
      continue;
    }
    const char renderer_prefix[] = "--debug-expressions-renderer=";
    const char *renderer = NULL;
    if (strcmp(arg, "--debug-expressions-renderer") == 0) {
      if ((i + 1) >= argc || argv[i + 1][0] == '-')
        return cli_error(error, error_size, "renderer option requires a name");
      i++;
      renderer = argv[i];
    } else if (strncmp(arg, renderer_prefix, sizeof(renderer_prefix) - 1u) == 0) {
      // Skip the option prefix, excluding its terminating NUL.
      renderer = arg + sizeof(renderer_prefix) - 1u;
    }
    if (renderer != NULL) {
      if (strcmp(renderer, "lispico") != 0 && strcmp(renderer, "lispico-confetti") != 0)
        return cli_error(error, error_size, "unknown expression renderer “%s”", renderer);
      options->debug_expressions_renderer = renderer;
      continue;
    }

    if (strcmp(arg, "--print-result") == 0) {
      options->print_result = true;
      options->print_result_explicit = true;
      continue;
    }
    if (strcmp(arg, "--no-print-result") == 0) {
      options->print_result = false;
      options->print_result_explicit = true;
      continue;
    }

    if (strcmp(arg, "--symbol-hash-cache") == 0) {
      options->symbol_hash_cache = true;
      continue;
    }
    if (strcmp(arg, "--no-symbol-hash-cache") == 0) {
      options->symbol_hash_cache = false;
      continue;
    }
    if (strcmp(arg, "--symbol-index-cache") == 0) {
      options->symbol_index_cache = true;
      continue;
    }
    if (strcmp(arg, "--no-symbol-index-cache") == 0) {
      options->symbol_index_cache = false;
      continue;
    }

    if (strcmp(arg, "--memory-shredding") == 0) {
      options->memory_shredding = true;
      options->memory_shredding_explicit = true;
      continue;
    }
    if (strcmp(arg, "--no-memory-shredding") == 0) {
      options->memory_shredding = false;
      options->memory_shredding_explicit = true;
      continue;
    }

    if (strcmp(arg, "--print-storage-usage") == 0) {
      options->print_storage_usage = true;
      options->print_storage_usage_explicit = true;
      continue;
    }
    if (strcmp(arg, "--no-print-storage-usage") == 0) {
      options->print_storage_usage = false;
      options->print_storage_usage_explicit = true;
      continue;
    }

    if (strcmp(arg, "--no-source-map") == 0) {
      options->with_source_map = false;
      continue;
    }

    if (strcmp(arg, "--fixed-expression-storage") == 0) {
      options->fixed_expression_storage = true;
      continue;
    }

    // All four capacity options accept positive decimal u32 values in either
    // `NAME VALUE` or `NAME=VALUE` form. Validate relationships after parsing
    // so option order does not matter and repeated options use their last value.
    const struct {
      const char *name;
      uint32_t *capacity;
    } capacity_options[] = {
      { "--expression-initial-capacity", &options->expression_initial_capacity },
      { "--expression-max-capacity", &options->expression_max_capacity },
      {
        "--expression-allocation-initial-capacity",
        &options->expression_allocation_initial_capacity,
      },
      { "--expression-allocation-max-capacity", &options->expression_allocation_max_capacity },
    };
    bool capacity_option_matched = false;
    for (size_t j = 0; j < (sizeof(capacity_options) / sizeof(capacity_options[0])); ++j) {
      const char *name = capacity_options[j].name;
      size_t length = strlen(name);
      if (strncmp(arg, name, length) != 0) continue;

      const char *value = NULL;
      if (arg[length] == '\0') {
        if ((i + 1) >= argc || argv[i + 1][0] == '-')
          return cli_error(error, error_size, "option “%s” requires a capacity", name);
        i++;
        value = argv[i];
      } else if (arg[length] == '=') {
        // Skip the equals sign to access the value.
        value = arg + length + 1u;
      } else continue;

      uint32_t capacity = 0;
      if (!parse_array_index(value, &capacity) || capacity == 0)
        return cli_error(error, error_size, "invalid capacity for %s", name);
      *capacity_options[j].capacity = capacity;
      capacity_option_matched = true;
      break;
    }
    if (capacity_option_matched) continue;

    // The source-highlight mode is optional; environment defaults are resolved
    // by the desktop executable after the command line has been parsed.
    const char highlight_prefix[] = "--source-highlight=";
    const char highlight_sh_prefix[] = "--source-highlight-sh=";
    if (strncmp(arg, highlight_prefix, sizeof(highlight_prefix) - 1u) == 0) {
      const char *mode = arg + sizeof(highlight_prefix) - 1u;

      if (
        strcmp(mode, "none") != 0 &&
        strcmp(mode, "bat") != 0 &&
        strcmp(mode, "sh") != 0
      )
        return cli_error(error, error_size, "invalid value for --source-highlight");

      options->source_highlight = mode;
      continue;
    }
    if (strcmp(arg, "--source-highlight") == 0) {

      if (i + 1 >= argc)
        return cli_error(error, error_size, "option “%s” requires a mode", arg);

      ++i; // Consume the next value argument

      const char *mode = argv[i];

      if (
        strcmp(mode, "none") != 0 &&
        strcmp(mode, "bat") != 0 &&
        strcmp(mode, "sh") != 0
      )
        return cli_error(error, error_size, "invalid value for --source-highlight");

      options->source_highlight = mode;
      continue;
    }
    if (strncmp(arg, highlight_sh_prefix, sizeof(highlight_sh_prefix) - 1u) == 0) {
      options->source_highlight_sh = arg + sizeof(highlight_sh_prefix) - 1u;
      continue;
    }
    if (strcmp(arg, "--source-highlight-sh") == 0) {
      if (i + 1 >= argc)
        return cli_error(error, error_size, "option “%s” requires a command", arg);

      ++i; // Consume the next value argument

      options->source_highlight_sh = argv[i];
      continue;
    }

    // Configure how many lines preceding a failure are included in its excerpt.
    const char context_prefix[] = "--source-context-before=";
    if (strncmp(arg, context_prefix, sizeof(context_prefix) - 1u) == 0) {
      uint32_t count = 0;
      if (!parse_array_index(arg + sizeof(context_prefix) - 1u, &count))
        return cli_error(error, error_size, "invalid value for --source-context-before");
      options->source_context_before = count;
      continue;
    }
    if (strcmp(arg, "--source-context-before") == 0) {
      if (i + 1 >= argc)
        return cli_error(error, error_size, "option “%s” requires a line count", arg);
      ++i; // Consume the next value argument
      uint32_t count = 0;
      if (!parse_array_index(argv[i], &count))
        return cli_error(error, error_size, "invalid value for --source-context-before");
      options->source_context_before = count;
      continue;
    }

    if (strcmp(arg, "--source-file") == 0 || strcmp(arg, "-s") == 0) {
      // Not enough arguments to provide the value for the option
      if (i + 1 >= argc)
        return cli_error(error, error_size, "option “%s” requires a file path", arg);
      ++i; // Consume the next value argument
      CliParseStatus result =
        set_source_file(options, &source_specified, argv[i], error, error_size);
      if (result != CLI_PARSE_OK) return result;
      continue;
    }

    // When the option is set together with its value as one single argument
    const char prefix[] = "--source-file=";
    // -1 to exclude `\0` coming from the C string literal
    if (strncmp(arg, prefix, sizeof(prefix) - 1) == 0) {
      CliParseStatus result =
        set_source_file(options, &source_specified, arg + sizeof(prefix) - 1, error, error_size);
      if (result != CLI_PARSE_OK) return result;
      continue;
    }

    // Parse a mutable scalar definition.
    if (strcmp(arg, "--var") == 0) {
      // Not enough arguments to provide the name and the type+value for the variable
      if (argc - i <= 2)
        return cli_error(error, error_size, "option “%s” requires NAME and TYPE:VALUE", arg);

      CliParseStatus result = parse_variable(
        options,
        argc,
        argv[i + 1], // Variable name
        argv[i + 2], // Variable TYPE:VALUE
        error,
        error_size
      );

      if (result != CLI_PARSE_OK) return result;
      i += 2; // Skip variable name and TYPE:VALUE arguments
      continue;
    }

    // Dense arrays consume exactly LENGTH following elements; sparse arrays
    // are created empty and can be populated with later `--arr-set` options.
    if (strcmp(arg, "--arr") == 0 || strcmp(arg, "--arr-new") == 0) {
      // Not enough arguments to provide array name, array type, and array length
      if (argc - i <= 3)
        return cli_error(error, error_size, "option “%s” requires NAME, TYPE and LENGTH", arg);

      bool with_values = (strcmp(arg, "--arr") == 0);
      CliParseStatus result = parse_array(
        options,
        argc,
        argv,
        i + 4, // Array values are starting wat this index
        argv[i + 1], // Array name
        argv[i + 2], // Array item type
        argv[i + 3], // Array length
        with_values, // Differentiator between `--arr` or `--arr-new`
        error,
        error_size
      );
      if (result != CLI_PARSE_OK) return result;

      uint32_t length = options->definitions[options->definition_count - 1u].as.array.length;
      i += 3; // Skip NAME, TYPE and LENGTH.
      if (with_values) i += (int)length; // Skip all elements, even option-looking ones.
      continue;
    }

    if (strcmp(arg, "--arr-set") == 0) {
      if (argc - i <= 3)
        return cli_error(error, error_size, "option “%s” requires NAME, INDEX and VALUE", arg);

      CliParseStatus result = parse_array_set(
        options,
        argv[i + 1], // Array name
        argv[i + 2], // Index of array element that is modified
        argv[i + 3], // A new value for that array element
        error,
        error_size
      );
      if (result != CLI_PARSE_OK) return result;
      i += 3; // Skip NAME, INDEX and VALUE.
      continue;
    }

    if (strcmp(arg, "--freeze") == 0) {
      // Not enough input in the arguments to provide a variable name to freeze
      if (i + 1 >= argc)
        return cli_error(error, error_size, "option “%s” requires NAME", arg);

      ++i; // Skip `--freeze`, land on the name of the variable
      CliDefinition *definition = find_definition(options, argv[i]);
      if (definition == NULL)
        return cli_error(error, error_size, "cannot freeze undefined CLI variable “%s”", argv[i]);

      definition->frozen = true;
      continue;
    }

    // Handle grouped short options (e.g. `-ph` for `-p` and `-h`).
    //
    // Note that `"-\0"` is considered a valid positional `-` argument
    // meaning `/dev/stdin`.
    if (arg[0] == '-' && arg[1] != '\0') {
      // Unrecognized `--…` option
      if (arg[1] == '-')
        return cli_error(error, error_size, "unknown option “%s”", arg);

      // Validate the entire cluster before acting on any flag. In particular,
      // an option that consumes the next argv element must be the last letter.
      for (size_t j = 1; arg[j] != '\0'; ++j) {
        if (arg[j] != 'p' && arg[j] != 'h' && arg[j] != 's')
          return cli_error(error, error_size, "unknown short option “-%c”", arg[j]);
        if (arg[j] == 's' && arg[j + 1] != '\0')
          return cli_error(error, error_size, "“-s” must be last in a short-option group");
      }

      // Help doesn’t require otherwise mandatory option values or source files.
      if (strchr(arg + 1, 'h') != NULL) return CLI_PARSE_HELP;

      for (size_t j = 1; arg[j] != '\0'; ++j) {
        if (arg[j] == 'p') {
          options->print_result = true;
          options->print_result_explicit = true;
        }
        if (arg[j] == 's') {
          if (i + 1 >= argc)
            return cli_error(error, error_size, "option “-s” requires a file path");
          ++i; // Consume the following argument as the source file path.
          CliParseStatus result =
            set_source_file(options, &source_specified, argv[i], error, error_size);
          if (result != CLI_PARSE_OK) return result;
        }
      }
      continue;
    }

    // Positional argument considered a source file path
    CliParseStatus result = set_source_file(options, &source_specified, arg, error, error_size);
    if (result != CLI_PARSE_OK) return result;
  }

  // Fixed mode uses the initial capacities as hard limits, regardless of
  // the supplied maximum options. Ownership is independent of growth.
  if (!options->fixed_expression_storage) {
    if (options->expression_initial_capacity > options->expression_max_capacity)
      return cli_error(error, error_size, "expression initial capacity exceeds maximum capacity");
    if (
      options->expression_allocation_initial_capacity > options->expression_allocation_max_capacity
    ) return cli_error(
      error,
      error_size,
      "expression allocation initial capacity exceeds maximum capacity"
    );
  }

  if (options->debug_expressions_renderer != NULL && !options->debug_expressions)
    return cli_error(error, error_size, "renderer selection requires --debug-expressions");
  return CLI_PARSE_OK;
}

void clean_cli_args(CliOptions *options) {
  if (options == NULL) return;

  ParseTimeDefinition *definition_node = options->compile_time_definitions;
  while (definition_node != NULL) {
    ParseTimeDefinition *next = definition_node->next;
    // The allocation includes the inline name and its terminating NUL (+1).
    wipe_memory(definition_node, sizeof(*definition_node) + strlen(definition_node->name) + 1u);
    free(definition_node);
    definition_node = next;
  }
  if (options->definitions != NULL) {
    // Wipe and free allocated `Array`s
    for (size_t i = 0; i < options->definition_count; ++i) {
      CliDefinition *definition = &options->definitions[i];
      if (definition->kind != SYM_ARRAY || definition->as.array.data == NULL) continue;

      // Intentionally not freeing `String`s of the `Array` becase CLI parser
      // does not own them, the `String` values are pointers to the strings
      // of `argv`.
      size_t element_size = array_element_size(definition->as.array.element_type);
      size_t bytes = (size_t)definition->as.array.length * element_size;
      wipe_memory(definition->as.array.data, bytes == 0 ? 1u : bytes);
      free(definition->as.array.data);
    }

    wipe_memory(options->definitions, options->definition_capacity * sizeof(CliDefinition));
    free(options->definitions);
  }
  wipe_memory(options, sizeof(*options));
}

void print_cli_usage(FILE *stream, const char *program_name) {
  fprintf(
    stream,
    "Usage: %s [OPTIONS] [SOURCE_FILE] [-- SCRIPT_ARGS…]\n"
    "\n"
    "Options:\n"
    "  -s, --source-file FILE         Read source from FILE (or “-” for stdin)\n"
    "      --source-file=FILE         Alternative form for the source path\n"
    "\n"
    "      --debug-expressions        Render expanded expressions without evaluation\n"
    "      --debug-expressions-renderer NAME\n"
    "                                 Select expression renderer\n"
    "      --debug-expressions-renderer=NAME\n"
    "                                 Alternative renderer selection\n"
    "\n"
    "  -p, --print-result             Print the final evaluation result\n"
    "      --no-print-result          Suppress final-result printing\n"
    "\n"
    "      --memory-shredding         Enable secure memory erasure\n"
    "      --no-memory-shredding      Disable secure memory erasure (default)\n"
    "\n"
    "      --print-storage-usage      Print storage usage to stderr\n"
    "      --no-print-storage-usage   Suppress storage usage printing (default)\n"
    "\n"
    "      --symbol-hash-cache        Cache parsed and scoped name hashes (default)\n"
    "      --no-symbol-hash-cache     Disable optional name hash caches\n"
    "\n"
    "      --symbol-index-cache       Cache exact symbol lookups (default)\n"
    "      --no-symbol-index-cache    Disable exact symbol lookup cache\n"
    "\n"
    "  -DNAME, -D NAME                Define a parse-time flag (repeatable)\n"
    "  -DNAME=TYPE:VALUE              Define a parse-time value (last wins)\n"
    "  -D NAME=TYPE:VALUE             Define a parse-time value (last wins)\n"
    "      --define NAME              Long form of -D (also --define=NAME)\n"
    "      --define NAME=TYPE:VALUE   Long form of -D (also --define=NAME=TYPE:VALUE)\n"
    "\n"
    "      --expression-initial-capacity N\n"
    "                                 Initial expressions (default: 4096)\n"
    "      --expression-max-capacity N\n"
    "                                 Maximum expressions (default: 1048576)\n"
    "      --expression-allocation-initial-capacity N\n"
    "                                 Initial allocations (default: 512)\n"
    "      --expression-allocation-max-capacity N\n"
    "                                 Maximum allocations (default: 131072)\n"
    "      --fixed-expression-storage\n"
    "                                 Disable growth; use initial capacities\n"
    "                                 Capacity options also accept NAME=N\n"
    "\n"
    "      --no-source-map            Use expression indices instead of line and column\n"
    "      --source-context-before N  Show N preceding source lines (default: 3)\n"
    "      --source-context-before=N  Alternative form of --source-context-before\n"
    "      --source-highlight=MODE    Source renderer: bat (default), none or sh\n"
    "      --source-highlight MODE    Alternative form of --source-highlight\n"
    "      --source-highlight-sh=CMD  Shell command for sh mode\n"
    "      --source-highlight-sh CMD  Alternative form of --source-highlight-sh\n"
    "\n"
    "      --var NAME TYPE:VAL        Define a mutable variable (repeatable)\n"
    "      --arr NAME TYPE N VALUE…   Define an array from N arguments\n"
    "      --arr-new NAME TYPE N      Define a zero-initialized array of length N\n"
    "      --arr-set NAME IDX VAL     Set an element of a previously defined array\n"
    "      --freeze NAME              Freeze a previously defined variable or array\n"
    "\n"
    "  -h, --help                     Display this help and exit\n"
    "\n"
    "Types: u32, i32, f32, s. Numeric true/false become typed 1/0.\n"
    "Array values are separate arguments; --freeze prevents later --arr-set.\n"
    "Short flags may be grouped, for example “-ps FILE”; “-s” must be last.\n"
    "Only arguments after “--” are forwarded in the script’s “args” array.\n"
    "The original “argc”/“argv” remain unchanged.\n",
    (program_name != NULL && program_name[0] != '\0' ? program_name : "lispico")
  );
}
