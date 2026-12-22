#define _POSIX_C_SOURCE 200809L

#include <assert.h>
#include <string.h>

#include "../../src/stdlib-output-bytes.h"

static size_t shredded;

static void record_shred(void *data, size_t size) {
  memset(data, 0, size);
  shredded += size;
}

static void check_mixed(ByteOrder order) {
  const unsigned char expected_le[] = {
    0x78, 0x56, 0x34, 0x12, 0xFE, 0xFF, 0xFF, 0xFF,
    0x00, 0x00, 0x00, 0x80, 0x45, 0x23, 0x81, 0x7F,
    0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x7F,
    0x00, 0x00, 0x80, 0x3F, 0x00, 0x00, 0x00, 0x80,
    0xFD, 0xFF, 0xFF, 0xFF, 0x45, 0x23, 0x81, 0x7F,
  };
  const uint32_t bits[] = { 0x7F812345, 1, 0x7F800000 };
  float floats[3];
  memcpy(floats, bits, sizeof(bits));
  int32_t integers[] = { 7, -2, INT32_MIN, 8 };
  Datum args[] = {
    { .kind = SYM_VARIABLE, .as.value = { .type = TYPE_U32, .as.u32 = 0x12345678 } },
    { .kind = SYM_ARRAY, .as.array = {
      .element_type = TYPE_I32,
      .length = 2,
      .data = integers + 1,
      .base = integers,
      .immutable_ref = true,
    } },
    { .kind = SYM_ARRAY, .as.array = { .element_type = TYPE_U32 } },
    { .kind = SYM_ARRAY, .as.array = {
      .element_type = TYPE_F32,
      .length = 3,
      .data = floats,
      .base = floats,
    } },
    { .kind = SYM_VARIABLE, .as.value = { .type = TYPE_F32, .as.f32 = 1.0f } },
    { .kind = SYM_VARIABLE, .as.value = { .type = TYPE_F32, .as.f32 = -0.0f } },
    { .kind = SYM_VARIABLE, .as.value = { .type = TYPE_I32, .as.i32 = -3 } },
    { .kind = SYM_VARIABLE, .as.value.type = TYPE_F32 },
  };
  size_t argc = sizeof(args) / sizeof(args[0]);
  memcpy(&args[argc - 1].as.value.as.f32, bits, sizeof(bits[0]));
  char error[ERR_MSG_SIZE] = {0};
  assert(validate_output_bytes(args, argc, "print-bytes", 1, &error));

  unsigned char output[sizeof(expected_le) + 1];
  FILE *stream = fmemopen(output, sizeof(output), "wb");
  assert(stream != NULL);
  assert(write_output_bytes(NULL, stream, args, argc, order));
  assert(ftell(stream) == (long)sizeof(expected_le));
  assert(fclose(stream) == 0);
  for (size_t i = 0; i < sizeof(expected_le); ++i) {
    size_t index = order == BYTE_ORDER_LE ? i : (i ^ 3u);
    assert(output[i] == expected_le[index]);
  }
  assert(memcmp(floats, bits, sizeof(bits)) == 0);
  assert(integers[1] == -2 && integers[2] == INT32_MIN);
}

static void check_array(ByteOrder order, uint32_t length) {
  uint32_t words[513];
  for (uint32_t i = 0; i < length; ++i) words[i] = 0x12340000u + i;
  Datum arg = {
    .kind = SYM_ARRAY,
    .as.array = { .element_type = TYPE_U32, .length = length, .data = words, .base = words },
  };
  MemoryState memory = { .custom = true, .operations = default_memory_operations() };
  memory.operations.as.simple.shred = record_shred;
  shredded = 0;
  unsigned char output[sizeof(words) + 1];
  FILE *stream = fmemopen(output, sizeof(output), "wb");
  assert(stream != NULL);
  assert(write_output_bytes(&memory, stream, &arg, 1, order));
  assert(ftell(stream) == (long)(4 * length));
  assert(fclose(stream) == 0);
  assert(shredded == (order == host_endianness() ? 0 : 4 * (length > 256 ? 256 : length)));
  for (uint32_t i = 0; i < length; ++i) {
    assert(words[i] == 0x12340000u + i);
    for (size_t j = 0; j < 4; ++j) {
      size_t shift = 8 * (order == BYTE_ORDER_LE ? j : 3 - j);
      assert(output[4 * i + j] == (unsigned char)(words[i] >> shift));
    }
  }

  // A failed write must also release the temporary representation.
  stream = fmemopen(output, sizeof(output), "rb");
  assert(stream != NULL);
  shredded = 0;
  assert(!write_output_bytes(&memory, stream, &arg, 1, order));
  assert(ferror(stream));
  assert((shredded != 0) == (order != host_endianness()));
  assert(fclose(stream) == 0);
}

static void check_validation(void) {
  Datum invalid[] = {
    { .kind = SYM_EMPTY },
    { .kind = SYM_LABEL },
    { .kind = SYM_VARIABLE, .as.value.type = TYPE_VOID },
    { .kind = SYM_VARIABLE, .as.value.type = TYPE_STRING },
    { .kind = SYM_ARRAY, .as.array.element_type = TYPE_STRING },
    { .kind = SYM_ARRAY, .as.array = { .element_type = TYPE_U32, .length = 1 } },
  };
  Datum args[2] = {
    { .kind = SYM_VARIABLE, .as.value = { .type = TYPE_I32, .as.i32 = -1 } },
  };
  for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
    args[1] = invalid[i];
    char error[ERR_MSG_SIZE] = {0};
    assert(!validate_output_bytes(args, 2, "write-file-bytes", 2, &error));
    assert(strstr(error, "(write-file-bytes) argument 3") != NULL);
  }
}

int main(void) {
  check_validation();
  const ByteOrder orders[] = { BYTE_ORDER_LE, BYTE_ORDER_BE };
  for (size_t i = 0; i < 2; ++i) {
    check_mixed(orders[i]);
    check_array(orders[i], 255);
    check_array(orders[i], 256);
    check_array(orders[i], 257);
    check_array(orders[i], 513);
  }
  return 0;
}
