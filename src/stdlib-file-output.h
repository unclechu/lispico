#pragma once

#include <stdio.h>

#include "c-string.h"

// Prepare the filename, then validate all content before opening the destination.
// The caller owns the CString and must clean it on both success and failure.
bool prepare_file_output(
  Interpreter *interpreter,
  const Datum *args,
  size_t argc,
  const char *fn_name,
  CString *filename,
  char (*fail_msg)[ERR_MSG_SIZE]
);

// Every successful open requires one finish, even after a short write.
// Borrowed standard streams stay locked between these calls.
FILE* open_file_output(
  const char *filename,
  bool append,
  const char *fn_name,
  char (*fail_msg)[ERR_MSG_SIZE]
);

bool finish_file_output(
  FILE *file,
  bool success,
  const char *filename,
  const char *fn_name,
  char (*fail_msg)[ERR_MSG_SIZE]
);
