#define _POSIX_C_SOURCE 200809L

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../../src/stdlib-file-io-bytes.h"
#include "../../src/storage.h"

static void check_call(
  NativeFunction function,
  const Datum *args,
  size_t argc,
  const char *error
) {
  // A temporary filename copy must work even without runtime allocation slots.
  Interpreter interpreter = {0};
  Datum result = function(&interpreter, args, argc);
  assert(result.kind == SYM_EMPTY);
  assert(interpreter.runtime_allocation_count == 0);
  if (error == NULL) {
    assert(interpreter.eval_outcome.kind == EVAL_OK);
  } else {
    assert(interpreter.eval_outcome.kind == EVAL_FAIL);
    assert(strstr(interpreter.eval_outcome.as.fail_msg, error) != NULL);
  }
}

static void check_file(const char *path, const unsigned char *expected, size_t length) {
  FILE *file = fopen(path, "rb");
  assert(file != NULL);
  for (size_t i = 0; i < length; ++i) assert(fgetc(file) == expected[i]);
  assert(fgetc(file) == EOF && !ferror(file));
  assert(fclose(file) == 0);
}

int main(void) {
  char path[] = "/tmp/lispico-file-bytes-XXXXXX";
  int fd = mkstemp(path);
  assert(fd >= 0);
  assert(close(fd) == 0);

  // The filename and array are both interior views. Neither includes its suffix.
  char storage[sizeof(path) + 2];
  snprintf(storage, sizeof(storage), "@%s!", path);
  uint32_t words[] = { 7, 0x12345678, 0, 9 };
  Datum args[] = {
    { .kind = SYM_VARIABLE, .as.value = { .type = TYPE_STRING, .as.string = {
      .base = storage,
      .data = storage + 1,
      .length = strlen(path),
      .immutable_ref = true,
    } } },
    { .kind = SYM_VARIABLE, .as.value = { .type = TYPE_F32, .as.f32 = -0.0f } },
    { .kind = SYM_ARRAY, .as.array = {
      .element_type = TYPE_U32,
      .data = words + 1,
      .base = words,
      .length = 2,
      .immutable_ref = true,
    } },
    { .kind = SYM_VARIABLE, .as.value = { .type = TYPE_I32, .as.i32 = -2 } },
    { .kind = SYM_ARRAY, .as.array.element_type = TYPE_STRING },
  };
  const unsigned char expected[] = {
    0x00, 0x00, 0x00, 0x80, 0x78, 0x56, 0x34, 0x12,
    0x00, 0x00, 0x00, 0x00, 0xFE, 0xFF, 0xFF, 0xFF,
    0x80, 0x00, 0x00, 0x00, 0x12, 0x34, 0x56, 0x78,
    0x00, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0xFF, 0xFE,
  };
  check_call(std_write_file_bytes_le, args, 4, NULL);
  check_call(std_append_file_bytes_be, args, 4, NULL);
  check_file(path, expected, sizeof(expected));
  assert(words[1] == 0x12345678);

  // No truncation or partial append on an invalid final argument.
  check_call(std_write_file_bytes, NULL, 0, "expects a filename");
  check_call(std_append_file_bytes, args, 1, "at least 1 content argument");
  check_call(std_write_file_bytes, args + 1, 2, "string filename");
  check_call(std_write_file_bytes_be, args, 5, "(write-file-bytes-be) argument 5");
  check_call(std_append_file_bytes_le, args, 5, "(append-file-bytes-le) argument 5");
  check_file(path, expected, sizeof(expected));

  check_call(std_write_file_bytes_be, args, 2, NULL);
  check_file(path, expected + 16, 4);
  args[1] = args[2];
  check_call(std_write_file_bytes, args, 2, NULL);
  check_call(std_append_file_bytes, args, 2, NULL);
  uint32_t native[] = { 0x12345678, 0, 0x12345678, 0 };
  check_file(path, (const unsigned char *)native, sizeof(native));

  args[1] = (Datum) { .kind = SYM_ARRAY, .as.array.element_type = TYPE_F32 };
  check_call(std_append_file_bytes_le, args, 2, NULL);
  check_file(path, (const unsigned char *)native, sizeof(native));
  check_call(std_write_file_bytes_le, args, 2, NULL);
  check_file(path, NULL, 0);
  assert(unlink(path) == 0);

  // Missing files are created only after the entire call passes validation.
  check_call(std_append_file_bytes_be, args, 5, "argument 5");
  check_call(std_write_file_bytes_le, args, 5, "argument 5");
  assert(access(path, F_OK) != 0);
  check_call(std_append_file_bytes_be, args, 2, NULL);
  check_file(path, NULL, 0);
  assert(unlink(path) == 0);

  storage[2] = '\0';
  check_call(std_write_file_bytes, args, 2, "invalid filename");
  args[0].as.value.as.string.length = 0;
  check_call(std_append_file_bytes, args, 2, "invalid filename");
  return 0;
}
