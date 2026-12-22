#pragma once

#include "stdlib-macros.h"
#include "symbol.h"

ADD_STDLIB_FN_TYPE_DEF(std_print_bytes);
ADD_STDLIB_FN_TYPE_DEF(std_println_bytes);
ADD_STDLIB_FN_TYPE_DEF(std_eprint_bytes);
ADD_STDLIB_FN_TYPE_DEF(std_eprintln_bytes);
ADD_STDLIB_FN_TYPE_DEF(std_print_bytes_le);
ADD_STDLIB_FN_TYPE_DEF(std_println_bytes_le);
ADD_STDLIB_FN_TYPE_DEF(std_eprint_bytes_le);
ADD_STDLIB_FN_TYPE_DEF(std_eprintln_bytes_le);
ADD_STDLIB_FN_TYPE_DEF(std_print_bytes_be);
ADD_STDLIB_FN_TYPE_DEF(std_println_bytes_be);
ADD_STDLIB_FN_TYPE_DEF(std_eprint_bytes_be);
ADD_STDLIB_FN_TYPE_DEF(std_eprintln_bytes_be);

#define POPULATE_STDLIB_PRINT_BYTES_NATIVE() \
  ADD_FN_SYMBOL("print-bytes", std_print_bytes); \
  ADD_FN_SYMBOL("println-bytes", std_println_bytes); \
  ADD_FN_SYMBOL("eprint-bytes", std_eprint_bytes); \
  ADD_FN_SYMBOL("eprintln-bytes", std_eprintln_bytes);

#define POPULATE_STDLIB_PRINT_BYTES_LE() \
  ADD_FN_SYMBOL("print-bytes-le", std_print_bytes_le); \
  ADD_FN_SYMBOL("println-bytes-le", std_println_bytes_le); \
  ADD_FN_SYMBOL("eprint-bytes-le", std_eprint_bytes_le); \
  ADD_FN_SYMBOL("eprintln-bytes-le", std_eprintln_bytes_le);

#define POPULATE_STDLIB_PRINT_BYTES_BE() \
  ADD_FN_SYMBOL("print-bytes-be", std_print_bytes_be); \
  ADD_FN_SYMBOL("println-bytes-be", std_println_bytes_be); \
  ADD_FN_SYMBOL("eprint-bytes-be", std_eprint_bytes_be); \
  ADD_FN_SYMBOL("eprintln-bytes-be", std_eprintln_bytes_be);

#define POPULATE_STDLIB_PRINT_BYTES() \
  POPULATE_STDLIB_PRINT_BYTES_NATIVE() \
  POPULATE_STDLIB_PRINT_BYTES_LE() \
  POPULATE_STDLIB_PRINT_BYTES_BE()
