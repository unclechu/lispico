#include "stdlib-file-io-bytes.h"
#include "stdlib-file-output.h"
#include "stdlib-output-bytes.h"
#include "storage.h"

static Datum std_write_file_bytes_impl(
  Interpreter *interpreter,
  const Datum *args,
  size_t argc,
  bool append,
  ByteOrder order,
  const char *fn_name
) {
  Datum return_value = { .kind = SYM_EMPTY };
  char fail_msg[ERR_MSG_SIZE] = {'\0'};
  CString filename = {0};

  if (!prepare_file_output(interpreter, args, argc, fn_name, &filename, &fail_msg)) goto fail;
  if (!validate_output_bytes(args + 1, argc - 1, fn_name, 2, &fail_msg)) goto fail;

  FILE *file = open_file_output(filename.data, append, fn_name, &fail_msg);
  if (file == NULL) goto fail;
  bool success = write_output_bytes(&interpreter->memory, file, args + 1, argc - 1, order);
  if (!finish_file_output(file, success, filename.data, fn_name, &fail_msg)) goto fail;

  clean_c_string_with_memory(&interpreter->memory, &filename);
  return return_value;

  fail:
    clean_c_string_with_memory(&interpreter->memory, &filename);
    report_evaluation_failure(interpreter, fail_msg);
    memory_shred(&interpreter->memory, fail_msg, sizeof(fail_msg));
    return return_value;
}

#define DEFINE_FILE_BYTES(name, fn_name, append, order) \
  Datum std_##name(Interpreter *interpreter, const Datum *args, size_t argc) { \
    return std_write_file_bytes_impl(interpreter, args, argc, append, order, fn_name); \
  }

DEFINE_FILE_BYTES(write_file_bytes, "write-file-bytes", false, host_endianness())
DEFINE_FILE_BYTES(append_file_bytes, "append-file-bytes", true, host_endianness())

DEFINE_FILE_BYTES(write_file_bytes_le, "write-file-bytes-le", false, BYTE_ORDER_LE)
DEFINE_FILE_BYTES(append_file_bytes_le, "append-file-bytes-le", true, BYTE_ORDER_LE)

DEFINE_FILE_BYTES(write_file_bytes_be, "write-file-bytes-be", false, BYTE_ORDER_BE)
DEFINE_FILE_BYTES(append_file_bytes_be, "append-file-bytes-be", true, BYTE_ORDER_BE)
