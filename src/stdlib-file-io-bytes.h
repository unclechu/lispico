#pragma once

#include "stdlib-macros.h"
#include "symbol.h"

ADD_STDLIB_FN_TYPE_DEF(std_write_file_bytes);
ADD_STDLIB_FN_TYPE_DEF(std_append_file_bytes);
ADD_STDLIB_FN_TYPE_DEF(std_write_file_bytes_le);
ADD_STDLIB_FN_TYPE_DEF(std_append_file_bytes_le);
ADD_STDLIB_FN_TYPE_DEF(std_write_file_bytes_be);
ADD_STDLIB_FN_TYPE_DEF(std_append_file_bytes_be);

#define POPULATE_STDLIB_FILE_IO_BYTES_NATIVE() \
  ADD_FN_SYMBOL("write-file-bytes", std_write_file_bytes); \
  ADD_FN_SYMBOL("append-file-bytes", std_append_file_bytes);

#define POPULATE_STDLIB_FILE_IO_BYTES_LE() \
  ADD_FN_SYMBOL("write-file-bytes-le", std_write_file_bytes_le); \
  ADD_FN_SYMBOL("append-file-bytes-le", std_append_file_bytes_le);

#define POPULATE_STDLIB_FILE_IO_BYTES_BE() \
  ADD_FN_SYMBOL("write-file-bytes-be", std_write_file_bytes_be); \
  ADD_FN_SYMBOL("append-file-bytes-be", std_append_file_bytes_be);

#define POPULATE_STDLIB_FILE_IO_BYTES() \
  POPULATE_STDLIB_FILE_IO_BYTES_NATIVE() \
  POPULATE_STDLIB_FILE_IO_BYTES_LE() \
  POPULATE_STDLIB_FILE_IO_BYTES_BE()
