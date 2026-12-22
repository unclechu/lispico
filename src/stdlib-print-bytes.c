#include "stdlib-print-bytes.h"
#include "stdlib-output-bytes.h"
#include "stdlib-print.h"
#include "storage.h"

static Datum std_print_bytes_impl(
  Interpreter *interpreter,
  const Datum *args,
  size_t argc,
  const char *fn_name,
  FILE *stream,
  bool newline,
  ByteOrder order
) {
  Datum return_value = { .kind = SYM_EMPTY };
  char fail_msg[ERR_MSG_SIZE];

  if (argc == 0 && !newline) {
    snprintf(fail_msg, sizeof(fail_msg), "(%s) expects at least 1 argument", fn_name);
    goto fail;
  }
  if (!validate_output_bytes(args, argc, fn_name, 1, &fail_msg)) goto fail;

  // Keep the entire payload and its optional trailing byte under the same stream lock.
  lock_standard_output(stream);
  bool success = write_output_bytes(&interpreter->memory, stream, args, argc, order);
  if (success && newline) success = fputc('\n', stream) != EOF && !ferror(stream);
  unlock_standard_output(stream);

  if (success) return return_value;
  snprintf(
    fail_msg,
    sizeof(fail_msg),
    "(%s) failed to write to %s",
    fn_name,
    stream == stdout ? "stdout" : "stderr"
  );

  fail:
    report_evaluation_failure(interpreter, fail_msg);
    memory_shred(&interpreter->memory, fail_msg, sizeof(fail_msg));
    return return_value;
}

#define DEFINE_PRINT_BYTES(name, fn_name, stream, newline, order) \
  Datum std_##name(Interpreter *interpreter, const Datum *args, size_t argc) { \
    return std_print_bytes_impl(interpreter, args, argc, fn_name, stream, newline, order); \
  }

DEFINE_PRINT_BYTES(print_bytes, "print-bytes", stdout, false, host_endianness())
DEFINE_PRINT_BYTES(println_bytes, "println-bytes", stdout, true, host_endianness())
DEFINE_PRINT_BYTES(eprint_bytes, "eprint-bytes", stderr, false, host_endianness())
DEFINE_PRINT_BYTES(eprintln_bytes, "eprintln-bytes", stderr, true, host_endianness())

DEFINE_PRINT_BYTES(print_bytes_le, "print-bytes-le", stdout, false, BYTE_ORDER_LE)
DEFINE_PRINT_BYTES(println_bytes_le, "println-bytes-le", stdout, true, BYTE_ORDER_LE)
DEFINE_PRINT_BYTES(eprint_bytes_le, "eprint-bytes-le", stderr, false, BYTE_ORDER_LE)
DEFINE_PRINT_BYTES(eprintln_bytes_le, "eprintln-bytes-le", stderr, true, BYTE_ORDER_LE)

DEFINE_PRINT_BYTES(print_bytes_be, "print-bytes-be", stdout, false, BYTE_ORDER_BE)
DEFINE_PRINT_BYTES(println_bytes_be, "println-bytes-be", stdout, true, BYTE_ORDER_BE)
DEFINE_PRINT_BYTES(eprint_bytes_be, "eprint-bytes-be", stderr, false, BYTE_ORDER_BE)
DEFINE_PRINT_BYTES(eprintln_bytes_be, "eprintln-bytes-be", stderr, true, BYTE_ORDER_BE)
