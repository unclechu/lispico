#include <string.h>

#include "stdlib-output-bytes.h"

static_assert(sizeof(float) == sizeof(uint32_t), "Binary output requires 32-bit floats");

// Borrow only the visible elements. Never serialize a descriptor or read through
// the backing allocation’s base pointer when the view starts inside an array.
static bool numeric_span(const Datum *arg, const void **data, size_t *length) {
  if (arg->kind == SYM_VARIABLE) {
    const Value *value = &arg->as.value;
    *length = 1;
    switch (value->type) {
      case TYPE_U32: *data = &value->as.u32; return true;
      case TYPE_I32: *data = &value->as.i32; return true;
      case TYPE_F32: *data = &value->as.f32; return true;
      default: return false;
    }
  }

  if (arg->kind != SYM_ARRAY) return false;
  const Array *array = &arg->as.array;
  switch (array->element_type) {
    case TYPE_U32:
    case TYPE_I32:
    case TYPE_F32:
      break;
    default:
      return false;
  }

  if (array->length != 0 && array->data == NULL) return false;
#if SIZE_MAX <= UINT32_MAX
  if (array->length > (SIZE_MAX / sizeof(uint32_t))) return false;
#endif
  *data = array->data;
  *length = array->length;
  return true;
}

bool validate_output_bytes(
  const Datum *args,
  size_t argc,
  const char *fn_name,
  size_t first_argument,
  char (*fail_msg)[ERR_MSG_SIZE]
) {
  for (size_t i = 0; i < argc; ++i) {
    const void *data;
    size_t length;
    if (numeric_span(&args[i], &data, &length)) continue;
    snprintf(
      *fail_msg,
      sizeof(*fail_msg),
      "(%s) argument %zu must be a number or a numeric array",
      fn_name,
      first_argument + i
    );
    return false;
  }
  return true;
}

static bool write_swapped_bytes(
  const MemoryState *memory,
  FILE *stream,
  const unsigned char *data,
  size_t length
) {
  uint32_t buffer[256];
  const size_t capacity = sizeof(buffer) / sizeof(buffer[0]);
  size_t used = length < capacity ? length : capacity;
  bool success = true;
  while (length != 0) {
    size_t count = length < capacity ? length : capacity;
    // Copy representations, including signed zero and NaN payloads, without float arithmetic.
    memcpy(buffer, data, count * sizeof(buffer[0]));
    for (size_t i = 0; i < count; ++i) buffer[i] = byte_swap_u32(buffer[i]);
    if (fwrite(buffer, sizeof(buffer[0]), count, stream) != count || ferror(stream)) {
      success = false;
      break;
    }
    data += count * sizeof(buffer[0]);
    length -= count;
  }
  memory_shred(memory, buffer, used * sizeof(buffer[0]));
  return success;
}

bool write_output_bytes(
  const MemoryState *memory,
  FILE *stream,
  const Datum *args,
  size_t argc,
  ByteOrder order
) {
  if (order != BYTE_ORDER_LE && order != BYTE_ORDER_BE) return false;
  bool swap = order != host_endianness();
  for (size_t i = 0; i < argc; ++i) {
    const void *data;
    size_t length;
    if (!numeric_span(&args[i], &data, &length)) return false;
    if (length == 0) continue;
    if (swap) {
      if (!write_swapped_bytes(memory, stream, data, length)) return false;
    } else if (fwrite(data, sizeof(uint32_t), length, stream) != length || ferror(stream)) {
      return false;
    }
  }
  return true;
}
