#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "utils/term-colors.h"
#include "utils/report.h"
#include "../../src/number.h"

// Tests for `is_number_start`
typedef struct {
  const char *name;
  String text;
  bool expected;
} NumberStartTest;

// Tests for `parse_number_text`
typedef struct {
  const char *name;
  String text;
  ValueType target_type;
  NumberParseResult expected_status;
  Value expected_value;
} NumberTest;

// Preserve the exact byte length, including embedded NUL bytes.
#define TEXT(s) { .data = (s), .length = sizeof(s) - 1 }

int main(void) {
  set_term_colors();

  // Tests for `is_number_start`
  const NumberStartTest start_tests[] = {
    { "empty", TEXT(""), false },
    { "plus only", TEXT("+"), false },
    { "minus only", TEXT("-"), false },
    { "dot only", TEXT("."), false },
    { "plus dot", TEXT("+."), false },
    { "minus dot", TEXT("-."), false },

    { "zero", TEXT("0"), true },
    { "integer", TEXT("123"), true },
    { "positive integer", TEXT("+123"), true },
    { "negative integer", TEXT("-123"), true },

    { "fraction", TEXT("1.5"), true },
    { "leading dot", TEXT(".123"), true },
    { "positive leading dot", TEXT("+.123"), true },
    { "negative leading dot", TEXT("-.123"), true },
    { "trailing dot", TEXT("1."), true },

    { "exponent", TEXT("1e3"), true },
    { "incomplete exponent", TEXT("1e"), true },
    { "trailing characters", TEXT("123abc"), true },
    { "embedded NUL", TEXT("1\0x"), true },

    { "name", TEXT("abc"), false },
    { "name with digit", TEXT("abc123"), false },
    { "leading space", TEXT(" 123"), false },
    { "leading NUL", TEXT("\0x"), false },
  };

  // Tests for `parse_number_text`
  const NumberTest tests[] = {
    { "0xFF as TYPE_VOID", TEXT("0xFF"), TYPE_VOID, NUMBER_PARSE_OK,
      { .type = TYPE_U32, .as.u32 = 255 } },
    { "+0xFF as TYPE_VOID", TEXT("+0xFF"), TYPE_VOID, NUMBER_PARSE_OK,
      { .type = TYPE_U32, .as.u32 = 255 } },
    { "-0xFF as TYPE_VOID", TEXT("-0xFF"), TYPE_VOID, NUMBER_PARSE_OK,
      { .type = TYPE_I32, .as.i32 = -255 } },
    { "0xFFFF_FFFF as TYPE_VOID", TEXT("0xFFFF_FFFF"), TYPE_VOID, NUMBER_PARSE_OK,
      { .type = TYPE_U32, .as.u32 = UINT32_MAX } },
    { "-0x80000000 as TYPE_VOID", TEXT("-0x80000000"), TYPE_VOID, NUMBER_PARSE_OK,
      { .type = TYPE_I32, .as.i32 = INT32_MIN } },
    { "0b0000_1111 as TYPE_VOID", TEXT("0b0000_1111"), TYPE_VOID, NUMBER_PARSE_OK,
      { .type = TYPE_U32, .as.u32 = 15 } },
    { "0o377_777 as TYPE_VOID", TEXT("0o377_777"), TYPE_VOID, NUMBER_PARSE_OK,
      { .type = TYPE_U32, .as.u32 = 131071 } },
    { "0o377 as TYPE_I32", TEXT("0o377"), TYPE_I32, NUMBER_PARSE_OK,
      { .type = TYPE_I32, .as.i32 = 255 } },
    { "0x0 as TYPE_VOID", TEXT("0x0"), TYPE_VOID, NUMBER_PARSE_OK,
      { .type = TYPE_U32, .as.u32 = 0 } },
    { "-0b0 as TYPE_VOID", TEXT("-0b0"), TYPE_VOID, NUMBER_PARSE_OK,
      { .type = TYPE_I32, .as.i32 = 0 } },
    { "0777 as TYPE_VOID", TEXT("0777"), TYPE_VOID, NUMBER_PARSE_OK,
      { .type = TYPE_U32, .as.u32 = 777 } },
    { "0xDEAD_BEEF as TYPE_U32", TEXT("0xDEAD_BEEF"), TYPE_U32, NUMBER_PARSE_OK,
      { .type = TYPE_U32, .as.u32 = UINT32_C(0xDEADBEEF) } },
    { "0x7FFF_FFFF as TYPE_I32", TEXT("0x7FFF_FFFF"), TYPE_I32, NUMBER_PARSE_OK,
      { .type = TYPE_I32, .as.i32 = INT32_MAX } },
    { "0x100000000 overflow", TEXT("0x100000000"), TYPE_VOID,
      NUMBER_PARSE_OUT_OF_RANGE, {0} },
    { "-0x80000001 overflow", TEXT("-0x80000001"), TYPE_VOID,
      NUMBER_PARSE_OUT_OF_RANGE, {0} },
    { "0x80000000 overflow", TEXT("0x80000000"), TYPE_I32,
      NUMBER_PARSE_OUT_OF_RANGE, {0} },
    { "binary overflow", TEXT("0b100000000000000000000000000000000"), TYPE_VOID,
      NUMBER_PARSE_OUT_OF_RANGE, {0} },
    { "0o40000000000 overflow", TEXT("0o40000000000"), TYPE_VOID,
      NUMBER_PARSE_OUT_OF_RANGE, {0} },
    { "invalid 0XFF", TEXT("0XFF"), TYPE_VOID, NUMBER_PARSE_INVALID, {0} },
    { "invalid 0B10", TEXT("0B10"), TYPE_VOID, NUMBER_PARSE_INVALID, {0} },
    { "invalid 0O17", TEXT("0O17"), TYPE_VOID, NUMBER_PARSE_INVALID, {0} },
    { "invalid 0xff", TEXT("0xff"), TYPE_VOID, NUMBER_PARSE_INVALID, {0} },
    { "invalid 0xAf", TEXT("0xAf"), TYPE_VOID, NUMBER_PARSE_INVALID, {0} },
    { "invalid 0x", TEXT("0x"), TYPE_VOID, NUMBER_PARSE_INVALID, {0} },
    { "invalid 0b", TEXT("0b"), TYPE_VOID, NUMBER_PARSE_INVALID, {0} },
    { "invalid 0o", TEXT("0o"), TYPE_VOID, NUMBER_PARSE_INVALID, {0} },
    { "invalid 0x_1", TEXT("0x_1"), TYPE_VOID, NUMBER_PARSE_INVALID, {0} },
    { "invalid 0x1_", TEXT("0x1_"), TYPE_VOID, NUMBER_PARSE_INVALID, {0} },
    { "invalid 0x1__2", TEXT("0x1__2"), TYPE_VOID, NUMBER_PARSE_INVALID, {0} },
    { "invalid 0b2", TEXT("0b2"), TYPE_VOID, NUMBER_PARSE_INVALID, {0} },
    { "invalid 0o8", TEXT("0o8"), TYPE_VOID, NUMBER_PARSE_INVALID, {0} },
    { "invalid 0xG", TEXT("0xG"), TYPE_VOID, NUMBER_PARSE_INVALID, {0} },
    { "invalid 0x1.0", TEXT("0x1.0"), TYPE_VOID, NUMBER_PARSE_INVALID, {0} },
    { "invalid 0x1p2", TEXT("0x1p2"), TYPE_VOID, NUMBER_PARSE_INVALID, {0} },
    { "invalid 0xFFFFFFFFZ", TEXT("0xFFFFFFFFZ"), TYPE_VOID, NUMBER_PARSE_INVALID, {0} },
    { "invalid 0_1xFF", TEXT("0_1xFF"), TYPE_VOID, NUMBER_PARSE_INVALID, {0} },
    { "invalid -0x1", TEXT("-0x1"), TYPE_U32, NUMBER_PARSE_INVALID, {0} },
    { "invalid 0xFF", TEXT("0xFF"), TYPE_F32, NUMBER_PARSE_INVALID, {0} },

    { "1.", TEXT("1."), TYPE_VOID, NUMBER_PARSE_OK,
      { .type = TYPE_F32, .as.f32 = 1.0f } },

    { ".123", TEXT(".123"), TYPE_VOID, NUMBER_PARSE_OK,
      { .type = TYPE_F32, .as.f32 = 0.123f } },

    { "1.e3", TEXT("1.e3"), TYPE_VOID, NUMBER_PARSE_OK,
      { .type = TYPE_F32, .as.f32 = 1000.0f } },

    { "123 as i32", TEXT("123"), TYPE_I32, NUMBER_PARSE_OK,
      { .type = TYPE_I32, .as.i32 = 123 } },

    { "123 as f32", TEXT("123"), TYPE_F32, NUMBER_PARSE_OK,
      { .type = TYPE_F32, .as.f32 = 123.0f } },

    { "UINT32_MAX", TEXT("4294967295"), TYPE_U32, NUMBER_PARSE_OK,
      { .type = TYPE_U32, .as.u32 = UINT32_MAX } },

    { "u32 overflow", TEXT("4294967296"), TYPE_U32, NUMBER_PARSE_OUT_OF_RANGE, {0} },

    { "INT32_MIN", TEXT("-2147483648"), TYPE_I32, NUMBER_PARSE_OK,
      { .type = TYPE_I32, .as.i32 = INT32_MIN } },

    { "i32 underflow", TEXT("-2147483649"), TYPE_I32, NUMBER_PARSE_OUT_OF_RANGE, {0} },

    { "negative u32", TEXT("-1"), TYPE_U32, NUMBER_PARSE_INVALID, {0} },

    { "fractional i32", TEXT("1.5"), TYPE_I32, NUMBER_PARSE_INVALID, {0} },

    { "invalid exponent", TEXT("1e"), TYPE_VOID, NUMBER_PARSE_INVALID_EXPONENT, {0} },

    { "exponent as i32", TEXT("1.e3"), TYPE_I32, NUMBER_PARSE_INVALID, {0} },

    { "embedded NUL", TEXT("1\0x"), TYPE_VOID, NUMBER_PARSE_INVALID, {0} },

    { "underscores u32", TEXT("1_000_000"), TYPE_VOID, NUMBER_PARSE_OK,
      { .type = TYPE_U32, .as.u32 = 1000000 } },

    { "underscores i32", TEXT("-2_000_000"), TYPE_VOID, NUMBER_PARSE_OK,
      { .type = TYPE_I32, .as.i32 = -2000000 } },

    { "underscores f32", TEXT("1_234.5_0"), TYPE_VOID, NUMBER_PARSE_OK,
      { .type = TYPE_F32, .as.f32 = 1234.5f } },

    { "underscores exponent", TEXT("1_2e+2"), TYPE_VOID, NUMBER_PARSE_OK,
      { .type = TYPE_F32, .as.f32 = 1200.0f } },

    { "underscores exponent digits", TEXT("1.25e1_0"), TYPE_VOID, NUMBER_PARSE_OK,
      { .type = TYPE_F32, .as.f32 = 1.25e10f } },

    { "underscores explicit u32", TEXT("1_000"), TYPE_U32, NUMBER_PARSE_OK,
      { .type = TYPE_U32, .as.u32 = 1000 } },

    { "underscores explicit f32", TEXT("1_000"), TYPE_F32, NUMBER_PARSE_OK,
      { .type = TYPE_F32, .as.f32 = 1000.0f } },

    { "underscores u32 overflow", TEXT("4_294_967_296"), TYPE_VOID,
      NUMBER_PARSE_OUT_OF_RANGE, {0} },

    { "underscores i32 underflow", TEXT("-2_147_483_649"), TYPE_VOID,
      NUMBER_PARSE_OUT_OF_RANGE, {0} },

    { "leading underscore", TEXT("_100"), TYPE_VOID, NUMBER_PARSE_INVALID, {0} },
    { "trailing underscore", TEXT("100_"), TYPE_VOID, NUMBER_PARSE_INVALID, {0} },
    { "double underscore", TEXT("1__000"), TYPE_VOID, NUMBER_PARSE_INVALID, {0} },
    { "underscore before dot", TEXT("1_.5"), TYPE_VOID, NUMBER_PARSE_INVALID, {0} },
    { "underscore after dot", TEXT("1._5"), TYPE_VOID, NUMBER_PARSE_INVALID, {0} },
    { "underscore before exponent", TEXT("1_e3"), TYPE_VOID, NUMBER_PARSE_INVALID, {0} },
    { "underscore after exponent", TEXT("1e_3"), TYPE_VOID,
      NUMBER_PARSE_INVALID_EXPONENT, {0} },
    { "underscore after exponent sign", TEXT("1e+_3"), TYPE_VOID,
      NUMBER_PARSE_INVALID_EXPONENT, {0} },
    { "trailing exponent underscore", TEXT("1e3_"), TYPE_VOID,
      NUMBER_PARSE_INVALID, {0} },
  };

  size_t passed = 0;
  size_t failed = 0;

  print_test_header("is_number_start()");
  for (size_t i = 0; i < sizeof(start_tests) / sizeof(start_tests[0]); ++i) {
    const NumberStartTest *test = &start_tests[i];

    bool actual_result = is_number_start(test->text);
    bool ok = actual_result == test->expected;

    report_test(
      test->name,
      ok,
      test->expected ? "true" : "false",
      actual_result ? "true" : "false",
      &passed,
      &failed
    );
  }

  print_test_header("parse_number_text()");
  for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); ++i) {
    const NumberTest *test = &tests[i];
    Value result = {0};

    NumberParseResult status = parse_number_text(test->text, test->target_type, &result);

    bool ok = status == test->expected_status;

    if (ok && status == NUMBER_PARSE_OK) {
      ok = result.type == test->expected_value.type;

      if (ok) {
        switch (result.type) {
          case TYPE_U32: ok = result.as.u32 == test->expected_value.as.u32; break;
          case TYPE_I32: ok = result.as.i32 == test->expected_value.as.i32; break;
          case TYPE_F32:
            ok = isfinite(result.as.f32) && result.as.f32 == test->expected_value.as.f32;
            break;
          default: ok = false; break;
        }
      }
    }

    char expected[128] = {'\0'};
    snprintf(expected, sizeof(expected), "%d", (int)test->expected_status);
    char actual[128] = {'\0'};
    snprintf(actual, sizeof(actual), "%d", (int)status);
    report_test(test->name, ok, expected, actual, &passed, &failed);
  }

  return summary_report("Number", passed, failed);
}
