#include <stdio.h>
#include <string.h>

#include "stdlib-assertions.h"
#include "symbol-print.h"
#include "storage.h"
#include "wipe-memory.h"
#include "evaluate.h"

// Shared implementation for conditional `(assert)` and unconditional `(fail)`.
static Datum trigger_eval_failure(
  Interpreter *interpreter,
  const Datum *args,
  size_t argc,
  const char *fn_name,
  bool unconditional
) {
  Datum return_value = { .kind = SYM_EMPTY };
  char fail_msg[ERR_MSG_SIZE] = {'\0'};
  size_t message_index = unconditional ? 0 : 1;
  bool should_fail = true;

  // `(fail)` accepts any number of string fragments, including zero.
  // `(assert)` requires one condition, followed by any number of strings.
  if (!unconditional) {
    if (argc < 1) {
      snprintf(
        fail_msg,
        sizeof(fail_msg),
        "(%s) expects at least 1 argument",
        fn_name
      );
      goto fail;
    }

    if (args[0].kind != SYM_VARIABLE) {
      snprintf(fail_msg, sizeof(fail_msg), "(%s) condition must be a numeric value", fn_name);
      goto fail;
    }

    bool condition;
    switch (args[0].as.value.type) {
      case TYPE_U32: condition = args[0].as.value.as.u32 != 0; break;
      case TYPE_I32: condition = args[0].as.value.as.i32 != 0; break;
      case TYPE_F32: condition = args[0].as.value.as.f32 != 0.0f; break;
      default:
        snprintf(fail_msg, sizeof(fail_msg), "(%s) condition must be a numeric value", fn_name);
        goto fail;
    }

    should_fail = !condition;
  }

  // Both functions validate every message fragment, even when an
  // `(assert)` condition succeeds.
  for (size_t i = message_index; i < argc; ++i) {
    if (args[i].kind != SYM_VARIABLE || args[i].as.value.type != TYPE_STRING) {
      snprintf(fail_msg, sizeof(fail_msg), "(%s) message must be a string", fn_name);
      goto fail;
    }
    String message = args[i].as.value.as.string;
    if (should_fail && message.length != 0 && message.data == NULL) {
      snprintf(fail_msg, sizeof(fail_msg), "(%s) invalid message string", fn_name);
      goto fail;
    }
  }

  if (!should_fail) return return_value;

  const char *description = unconditional ? "evaluation failed" : "assertion failed";
  bool has_message = false;
  for (size_t i = message_index; i < argc; ++i) {
    if (args[i].as.value.as.string.length != 0) {
      has_message = true;
      break;
    }
  }
  if (has_message) {
    int prefix_length = snprintf(
      fail_msg,
      sizeof(fail_msg),
      "(%s) %s: ",
      fn_name,
      description
    );
    size_t used = prefix_length < 0 ? 0 : (size_t)prefix_length;
    if (used >= sizeof(fail_msg)) used = sizeof(fail_msg) - 1;

    // The evaluator’s failure message is a fixed-size C string. Append
    // directly into it without allocating or building an intermediate string.
    // Like the previous single-message implementation, embedded NUL ends the
    // visible diagnostic; all subsequent bytes are ignored.
    for (
      size_t i = message_index;
      i < argc && used < sizeof(fail_msg) - 1;
      ++i
    ) {
      String message = args[i].as.value.as.string;
      if (message.length == 0) continue;
      const char *nul = memchr(message.data, '\0', message.length);
      size_t available = nul == NULL ? message.length : (size_t)(nul - message.data);
      size_t capacity = sizeof(fail_msg) - used - 1;
      size_t copy_length = available < capacity ? available : capacity;
      if (copy_length != 0) {
        memcpy(fail_msg + used, message.data, copy_length);
        used += copy_length;
        fail_msg[used] = '\0';
      }
      if (nul != NULL) break;
    }
    goto fail;
  }

  snprintf(fail_msg, sizeof(fail_msg), "(%s) %s", fn_name, description);
  goto fail;

  fail:
    report_evaluation_failure(interpreter, fail_msg);
    memory_shred(&interpreter->memory, fail_msg, sizeof(fail_msg));
    return return_value;
}

// (assert) — Require a true numeric condition; concatenate optional failure fragments.
Datum std_assert(Interpreter *interpreter, const Datum *args, size_t argc) {
  return trigger_eval_failure(interpreter, args, argc, "assert", false);
}

// (fail) — Unconditionally fail evaluation with zero or more string fragments.
Datum std_fail(Interpreter *interpreter, const Datum *args, size_t argc) {
  return trigger_eval_failure(interpreter, args, argc, "fail", true);
}

// (fail-poly) — Unconditionally fail with native stringified message fragments.
Datum std_fail_poly(Interpreter *interpreter, const Datum *args, size_t argc) {
  Datum return_value = { .kind = SYM_EMPTY };
  char fail_msg[ERR_MSG_SIZE] = {'\0'};
  bool has_message = false;

  // Validate every argument before constructing the diagnostic, including
  // fragments that would not fit in the evaluator’s fixed-size buffer.
  for (size_t i = 0; i < argc; ++i) {
    size_t length;
    if (!measure_stringified_datum_with_memory(&interpreter->memory, args[i], &length)) {
      snprintf(
        fail_msg,
        sizeof(fail_msg),
        "(fail-poly) cannot stringify argument %zu",
        i + 1
      );
      goto fail;
    }
    if (length != 0) has_message = true;
  }

  snprintf(
    fail_msg,
    sizeof(fail_msg),
    "%s",
    has_message
      ? "(fail-poly) evaluation failed: "
      : "(fail-poly) evaluation failed"
  );
  if (!has_message) goto fail;

  // Each standalone string ends at its own first NUL, not at the end of
  // the entire message. The renderer preserves escaped NULs in arrays.
  size_t used = strlen(fail_msg);
  for (
    size_t i = 0;
    i < argc && used < (sizeof(fail_msg) - 1);
    ++i
  ) {
    size_t written;
    // Reserve one byte for the diagnostic’s trailing NUL. Large arrays and
    // strings are rendered into the remaining space without a heap buffer.
    if (
      !write_stringified_datum_prefix_with_memory(
        &interpreter->memory,
        args[i],
        fail_msg + used,
        (sizeof(fail_msg) - used) - 1,
        &written
      )
    ) {
      snprintf(
        fail_msg,
        sizeof(fail_msg),
        "(fail-poly) cannot stringify argument %zu",
        i + 1
      );
      goto fail;
    }
    used += written;
    fail_msg[used] = '\0';
  }
  goto fail;

  fail:
    report_evaluation_failure(interpreter, fail_msg);
    memory_shred(&interpreter->memory, fail_msg, sizeof(fail_msg));
    return return_value;
}
