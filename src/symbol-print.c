// A set of functions for getting string representations of `Symbol`-related types.

#include <string.h>
#include <stdio.h>
#include <inttypes.h>

#include "symbol-print.h"
#include "value-conversion.h"
#include "wipe-memory.h"

// Get a string representation of `SymbolKind` value
const char* show_SymbolKind(SymbolKind kind) {
  switch (kind) {
    case SYM_EMPTY: return "SYM_EMPTY";
    case SYM_VARIABLE: return "SYM_VARIABLE";
    case SYM_ARRAY: return "SYM_ARRAY";
    case SYM_LABEL: return "SYM_LABEL";
    case SYM_NATIVE_FUNCTION: return "SYM_NATIVE_FUNCTION";
    default: return "( ! Unexpected SymbolKind for show_SymbolKind ! )";
  }
}

// Get a string representation of `ValueType` value
const char* show_ValueType(ValueType type) {
  switch (type) {
    case TYPE_VOID: return "TYPE_VOID";
    case TYPE_U32: return "TYPE_U32";
    case TYPE_I32: return "TYPE_I32";
    case TYPE_F32: return "TYPE_F32";
    case TYPE_STRING: return "TYPE_STRING";
    default: return "( ! Unexpected ValueType for show_ValueType ! )";
  }
}

// A single renderer can measure, fill a caller-owned buffer, or write directly
// to a stream. The buffer capacity excludes its optional trailing NUL.
typedef struct {
  const MemoryState *memory;
  char *data;
  size_t capacity;
  FILE *stream;
  size_t length;
  bool truncate;
} ValueRenderTarget;

static bool render_bytes(ValueRenderTarget *target, const char *data, size_t length) {
  if (length == 0) return true;
  if (data == NULL || length > (SIZE_MAX - target->length)) return false;

  if (target->data != NULL) {
    size_t remaining = target->capacity - target->length;
    if (length > remaining) {
      if (!target->truncate) return false;
      // A diagnostic needs only the prefix that fits its fixed buffer.
      length = remaining;
    }
    if (length != 0) memcpy(target->data + target->length, data, length);
  } else if (target->stream != NULL) {
    // Bound each write even for very large borrowed strings.
    for (size_t offset = 0; offset < length;) {
      size_t remaining = length - offset;
      size_t chunk = remaining > 4096 ? 4096 : remaining;
      if (fwrite(data + offset, 1, chunk, target->stream) != chunk) return false;
      offset += chunk;
    }
  }

  target->length += length;
  return true;
}

static bool render_text(ValueRenderTarget *target, const char *text) {
  return render_bytes(target, text, strlen(text));
}

// Standalone textual strings end at their first NUL. A shortened view must
// retain its backing allocation and restrict writes through the view, just
// like str-take. Do not inspect bytes beyond the original visible range.
bool string_text_view(String source, String *result) {
  if (source.length != 0 && source.data == NULL) return false;
  *result = source;
  if (source.length == 0) return true;

  const char *terminator = memchr(source.data, '\0', source.length);
  if (terminator != NULL) {
    if (source.base == NULL) return false;
    result->length = (size_t)(terminator - source.data);
    result->immutable_ref = true;
    // The backing buffer is mutable through other references. Conservatively
    // do not promise a terminator at the end of this shortened view.
    result->nul_terminated = false;
  }
  return true;
}

// Quoted array elements and diagnostic strings preserve all bytes, including
// embedded NULs. Stream regular byte runs together rather than byte by byte.
static bool render_quoted_string(ValueRenderTarget *target, String string) {
  if (string.length != 0 && string.data == NULL) return false;
  if (!render_text(target, "\"")) return false;

  static const char hex[] = "0123456789ABCDEF";
  char escaped[4] = {'\\', 'x', '\0', '\0'};
  size_t start = 0;
  for (size_t i = 0; i < string.length; ++i) {
    unsigned char byte = (unsigned char)string.data[i];
    const char *escape = NULL;
    size_t escape_length = 2;

    switch (byte) {
      case '\0': escape = "\\0"; break;
      case '\n': escape = "\\n"; break;
      case '\r': escape = "\\r"; break;
      case '\t': escape = "\\t"; break;
      case '"': escape = "\\\""; break;
      case '\\': escape = "\\\\"; break;
      default:
        if (byte < 0x20 || byte == 0x7F) {
          escaped[2] = hex[byte >> 4];
          escaped[3] = hex[byte & 0x0F];
          escape = escaped;
          escape_length = sizeof(escaped);
        }
        break;
    }

    if (escape == NULL) continue;
    if (
      !render_bytes(target, string.data + start, i - start) ||
      !render_bytes(target, escape, escape_length)
    ) goto fail;
    start = i + 1;
  }

  if (
    start < string.length &&
    !render_bytes(target, string.data + start, string.length - start)
  ) goto fail;
  bool ok = render_text(target, "\"");
  memory_shred(target->memory, escaped, sizeof(escaped));
  return ok;

  fail:
    memory_shred(target->memory, escaped, sizeof(escaped));
    return false;
}

// Diagnostic rendering keeps the historical six-decimal float format.
// Stringification instead uses exactly the scalar conversion’s spelling.
static bool render_value(
  ValueRenderTarget *target,
  Value value,
  bool diagnostic,
  bool include_type,
  bool quote_string
) {
  if (
    include_type &&
    (
      !render_text(target, show_ValueType(value.type)) ||
      !render_text(target, "(")
    )
  ) return false;

  switch (value.type) {
    case TYPE_VOID:
      if (!diagnostic || !render_text(target, "void")) return false;
      break;

    case TYPE_U32:
    case TYPE_I32:
    case TYPE_F32: {
      char text[NUMBER_TEXT_CAPACITY];
      int length =
        (diagnostic && value.type == TYPE_F32)
          ? snprintf(text, sizeof(text), "%.6f", value.as.f32)
          : format_scalar_number(text, sizeof(text), value);
      bool ok = (
        length >= 0 &&
        (size_t)length < sizeof(text) &&
        render_bytes(target, text, (size_t)length)
      );
      memory_shred(target->memory, text, sizeof(text));
      if (!ok) return false;
      break;
    }

    case TYPE_STRING:
      if (quote_string) {
        if (!render_quoted_string(target, value.as.string)) return false;
      } else {
        String view;
        if (
          !string_text_view(value.as.string, &view) ||
          !render_bytes(target, view.data, view.length)
        ) return false;
      }
      break;

    default:
      return false;
  }

  return !include_type || render_text(target, ")");
}

// Borrow one element of a homogeneous array without allocating or copying
// its backing storage. String elements are rendered as quoted literals.
static bool write_Array_item_to_Value(const Array *array, uint32_t index, Value *value) {
  value->type = array->element_type;
  switch (array->element_type) {
    case TYPE_VOID: return true;
    case TYPE_U32:
      value->as.u32 = ((const uint32_t*)array->data)[index];
      return true;
    case TYPE_I32:
      value->as.i32 = ((const int32_t*)array->data)[index];
      return true;
    case TYPE_F32:
      value->as.f32 = ((const float*)array->data)[index];
      return true;
    case TYPE_STRING:
      value->as.string = ((const String*)array->data)[index];
      return true;
    default: return false;
  }
}

static bool render_array(ValueRenderTarget *target, Array array, bool diagnostic) {
  if (
    array.element_type != TYPE_U32 &&
    array.element_type != TYPE_I32 &&
    array.element_type != TYPE_F32 &&
    array.element_type != TYPE_STRING &&
    !(diagnostic && array.element_type == TYPE_VOID)
  ) return false;
  if (array.length != 0 && array.data == NULL && array.element_type != TYPE_VOID) return false;

  if (
    diagnostic &&
    (
      !render_text(target, "ARRAY(") ||
      !render_text(target, show_ValueType(array.element_type)) ||
      !render_text(target, ", ")
    )
  ) return false;
  if (!render_text(target, "[")) return false;

  for (uint32_t i = 0; i < array.length; ++i) {
    Value element;
    if (i != 0 && !render_text(target, ", ")) return false;
    if (
      !write_Array_item_to_Value(&array, i, &element) ||
      !render_value(target, element, diagnostic, false, true)
    ) return false;
  }

  return render_text(target, diagnostic ? "])" : "]");
}

static bool render_stringified_datum(ValueRenderTarget *target, Datum datum) {
  switch (datum.kind) {
    case SYM_VARIABLE: return render_value(target, datum.as.value, false, false, false);
    case SYM_ARRAY: return render_array(target, datum.as.array, false);
    default: return false;
  }
}

bool measure_stringified_datum_with_memory(const MemoryState *memory, Datum datum, size_t *length) {
  ValueRenderTarget target = { .memory = memory };
  if (!render_stringified_datum(&target, datum)) return false;
  *length = target.length;
  return true;
}

bool measure_stringified_datum(Datum datum, size_t *length) {
  return measure_stringified_datum_with_memory(NULL, datum, length);
}

bool write_stringified_datum_with_memory(
  const MemoryState *memory,
  Datum datum,
  char *data,
  size_t length
) {
  if (data == NULL) return false;
  ValueRenderTarget target = {
    .memory = memory,
    .data = data,
    .capacity = length,
  };
  return (
    render_stringified_datum(&target, datum) &&
    target.length == length
  );
}

bool write_stringified_datum(Datum datum, char *data, size_t length) {
  return write_stringified_datum_with_memory(NULL, datum, data, length);
}

// Render only the prefix that fits, without allocating the complete text.
// The caller reserves space for any trailing NUL separately.
bool write_stringified_datum_prefix_with_memory(
  const MemoryState *memory,
  Datum datum,
  char *data,
  size_t capacity,
  size_t *written
) {
  if (data == NULL) return false;
  ValueRenderTarget target = {
    .memory = memory,
    .data = data,
    .capacity = capacity,
    .truncate = true,
  };
  if (!render_stringified_datum(&target, datum)) return false;
  *written = target.length;
  return true;
}

bool write_stringified_datum_prefix(
  Datum datum,
  char *data,
  size_t capacity,
  size_t *written
) {
  return write_stringified_datum_prefix_with_memory(NULL, datum, data, capacity, written);
}

bool print_stringified_datum_with_memory(const MemoryState *memory, Datum datum, FILE *stream) {
  if (stream == NULL) return false;
  ValueRenderTarget target = { .memory = memory, .stream = stream };
  return render_stringified_datum(&target, datum);
}

bool print_stringified_datum(Datum datum, FILE *stream) {
  return print_stringified_datum_with_memory(NULL, datum, stream);
}

// The diagnostic APIs still return host-owned, NUL-terminated strings.
// Measure first, then render directly into the final allocation.
static bool render_diagnostic(ValueRenderTarget *target, Datum datum, bool include_type) {
  if (datum.kind == SYM_ARRAY) return render_array(target, datum.as.array, true);
  return render_value(target, datum.as.value, true, include_type, true);
}

static char* allocate_diagnostic(const MemoryState *memory, Datum datum, bool include_type) {
  ValueRenderTarget target = { .memory = memory };
  if (!render_diagnostic(&target, datum, include_type) || target.length == SIZE_MAX) return NULL;
  size_t length = target.length;
  char *data = memory_allocate(memory, length + 1); // Reserve the trailing NUL.
  if (data == NULL) return NULL;

  target = (ValueRenderTarget) {
    .memory = memory,
    .data = data,
    .capacity = length,
  };
  if (!render_diagnostic(&target, datum, include_type) || target.length != length) {
    memory_shred(memory, data, length + 1);
    memory_deallocate(memory, data);
    return NULL;
  }
  data[length] = '\0';
  return data;
}

char* show_String_with_memory(const MemoryState *memory, String string) {
  Datum datum = {
    .kind = SYM_VARIABLE,
    .as.value = {
      .type = TYPE_STRING,
      .as.string = string,
    },
  };
  return allocate_diagnostic(memory, datum, false);
}

char* show_String(String string) {
  return show_String_with_memory(NULL, string);
}

char* show_Value_with_memory(const MemoryState *memory, Value value) {
  Datum datum = {
    .kind = SYM_VARIABLE,
    .as.value = value,
  };
  return allocate_diagnostic(memory, datum, true);
}

char* show_Value(Value value) {
  return show_Value_with_memory(NULL, value);
}

char* show_Array_with_memory(const MemoryState *memory, Array array) {
  Datum datum = {
    .kind = SYM_ARRAY,
    .as.array = array,
  };
  return allocate_diagnostic(memory, datum, false);
}

char* show_Array(Array array) {
  return show_Array_with_memory(NULL, array);
}
