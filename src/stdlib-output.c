#include "stdlib-output.h"
#include "symbol-print.h"

bool validate_output_content_with_memory(
  const MemoryState *memory,
  Datum datum,
  OutputContentKind kind,
  const char *fn_name,
  size_t argument_index,
  char (*fail_msg)[ERR_MSG_SIZE]
) {
  switch (kind) {
    case OUTPUT_CHARS:
      if (datum.kind != SYM_VARIABLE || datum.as.value.type != TYPE_U32) {
        snprintf(
          *fail_msg,
          sizeof(*fail_msg),
          "(%s) argument %zu must be a u32 byte",
          fn_name,
          argument_index
        );
        return false;
      }
      if (datum.as.value.as.u32 > 255u) {
        snprintf(
          *fail_msg,
          sizeof(*fail_msg),
          "(%s) argument %zu byte value is out of range (0–255)",
          fn_name,
          argument_index
        );
        return false;
      }
      return true;

    case OUTPUT_POLY: {
      // Measure with the same renderer used for output. This validates even
      // the contents of string arrays before any destination is modified.
      size_t length;
      if (measure_stringified_datum_with_memory(memory, datum, &length)) return true;
      snprintf(
        *fail_msg,
        sizeof(*fail_msg),
        "(%s) cannot stringify argument %zu",
        fn_name,
        argument_index
      );
      return false;
    }

    default: return false;
  }
}

bool validate_output_content(
  Datum datum,
  OutputContentKind kind,
  const char *fn_name,
  size_t argument_index,
  char (*fail_msg)[ERR_MSG_SIZE]
) {
  return validate_output_content_with_memory(NULL, datum, kind, fn_name, argument_index, fail_msg);
}

bool write_output_content_with_memory(
  const MemoryState *memory,
  FILE *stream,
  Datum datum,
  OutputContentKind kind
) {
  switch (kind) {
    case OUTPUT_STRING: {
      String content = datum.as.value.as.string;
      // Preserve every byte of the original strict string representation.
      for (size_t offset = 0; offset < content.length;) {
        size_t remaining = content.length - offset;
        size_t chunk = remaining > 4096 ? 4096 : remaining;
        if (fwrite(content.data + offset, 1, chunk, stream) != chunk) return false;
        offset += chunk;
      }
      return true;
    }

    case OUTPUT_CHARS:
      return fputc((int)datum.as.value.as.u32, stream) != EOF;

    case OUTPUT_POLY:
      return print_stringified_datum_with_memory(memory, datum, stream);
  }

  return false;
}

bool write_output_content(FILE *stream, Datum datum, OutputContentKind kind) {
  return write_output_content_with_memory(NULL, stream, datum, kind);
}
