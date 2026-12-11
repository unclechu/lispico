#pragma once

#include "stdlib-macros.h"
#include "symbol.h"

ADD_STDLIB_FN_TYPE_DEF(std_file_exists);
ADD_STDLIB_FN_TYPE_DEF(std_file_type);
ADD_STDLIB_FN_TYPE_DEF(std_read_file);
ADD_STDLIB_FN_TYPE_DEF(std_write_file);
ADD_STDLIB_FN_TYPE_DEF(std_append_file);
ADD_STDLIB_FN_TYPE_DEF(std_write_file_chars);
ADD_STDLIB_FN_TYPE_DEF(std_append_file_chars);
ADD_STDLIB_FN_TYPE_DEF(std_write_file_poly);
ADD_STDLIB_FN_TYPE_DEF(std_append_file_poly);

#define POPULATE_STDLIB_FILE_IO() \
  ADD_FN_SYMBOL("file-exists", std_file_exists); \
  ADD_FN_SYMBOL("file-type", std_file_type); \
  ADD_FN_SYMBOL("read-file", std_read_file); \
  ADD_FN_SYMBOL("write-file", std_write_file); \
  ADD_FN_SYMBOL("append-file", std_append_file); \
  ADD_FN_SYMBOL("write-file-chars", std_write_file_chars); \
  ADD_FN_SYMBOL("append-file-chars", std_append_file_chars); \
  ADD_FN_SYMBOL("write-file-poly", std_write_file_poly); \
  ADD_FN_SYMBOL("append-file-poly", std_append_file_poly);
