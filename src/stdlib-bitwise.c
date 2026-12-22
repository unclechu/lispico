#include <float.h>

#include "bitwise-utils.h"
#include "byte-order.h"
#include "stdlib-bitwise.h"

// Bit casting and the serialized expression representation require binary32
// and two’s-complement signed integers with matching integer/float byte order.
static_assert(
  sizeof(float) == sizeof(uint32_t) &&
  FLT_RADIX == 2 &&
  FLT_MANT_DIG == 24 &&
  FLT_MAX_EXP == 128 &&
  FLT_MIN_EXP == -125 &&
  INT32_MIN == (-INT32_MAX - 1),
  "Bitwise operations require binary32 and two’s-complement i32"
);

Datum calculate_bit_and(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
) {
  if (argc < 2) return bitwise_failure(fail_msg, "bit-and", "expects at least two arguments");
  if (!bitwise_integer(&args[0]))
    return bitwise_failure(fail_msg, "bit-and", "expects integer operands of the same type");

  // Fold the complete word, preserving the first operand’s integer type.
  ValueType type = args[0].as.value.type;
  uint32_t bits = bitwise_bits(&args[0].as.value);
  for (size_t i = 1; i < argc; ++i) {
    if (!bitwise_integer(&args[i]) || args[i].as.value.type != type)
      return bitwise_failure(fail_msg, "bit-and", "expects integer operands of the same type");
    bits &= bitwise_bits(&args[i].as.value);
  }
  return bitwise_result(type, bits);
}

DEFINE_NUMERIC_RUNTIME_WRAPPER(bit_and)

Datum calculate_bit_or(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
) {
  if (argc < 2) return bitwise_failure(fail_msg, "bit-or", "expects at least two arguments");
  if (!bitwise_integer(&args[0]))
    return bitwise_failure(fail_msg, "bit-or", "expects integer operands of the same type");

  // Fold the complete word, preserving the first operand’s integer type.
  ValueType type = args[0].as.value.type;
  uint32_t bits = bitwise_bits(&args[0].as.value);
  for (size_t i = 1; i < argc; ++i) {
    if (!bitwise_integer(&args[i]) || args[i].as.value.type != type)
      return bitwise_failure(fail_msg, "bit-or", "expects integer operands of the same type");
    bits |= bitwise_bits(&args[i].as.value);
  }
  return bitwise_result(type, bits);
}

DEFINE_NUMERIC_RUNTIME_WRAPPER(bit_or)

Datum calculate_bit_xor(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
) {
  if (argc < 2) return bitwise_failure(fail_msg, "bit-xor", "expects at least two arguments");
  if (!bitwise_integer(&args[0]))
    return bitwise_failure(fail_msg, "bit-xor", "expects integer operands of the same type");

  // Fold the complete word, preserving the first operand’s integer type.
  ValueType type = args[0].as.value.type;
  uint32_t bits = bitwise_bits(&args[0].as.value);
  for (size_t i = 1; i < argc; ++i) {
    if (!bitwise_integer(&args[i]) || args[i].as.value.type != type)
      return bitwise_failure(fail_msg, "bit-xor", "expects integer operands of the same type");
    bits ^= bitwise_bits(&args[i].as.value);
  }
  return bitwise_result(type, bits);
}

DEFINE_NUMERIC_RUNTIME_WRAPPER(bit_xor)

Datum calculate_bit_not(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
) {
  if (argc != 1 || !bitwise_integer(&args[0]))
    return bitwise_failure(fail_msg, "bit-not", "expects one integer argument");
  return bitwise_result(args[0].as.value.type, ~bitwise_bits(&args[0].as.value));
}

DEFINE_NUMERIC_RUNTIME_WRAPPER(bit_not)

Datum calculate_bit_shl(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
) {
  if (argc != 2 || !bitwise_integer(&args[0]))
    return bitwise_failure(fail_msg, "bit-shl", "expects an integer and a count");
  if (!bitwise_valid_count(&args[1]))
    return bitwise_failure(fail_msg, "bit-shl", "expects a u32 count from 0 to 31");

  uint32_t bits = bitwise_bits(&args[0].as.value);
  uint32_t count = args[1].as.value.as.u32;
  // Unsigned shifting discards bits beyond the 32-bit word.
  bits <<= count;
  return bitwise_result(args[0].as.value.type, bits);
}

DEFINE_NUMERIC_RUNTIME_WRAPPER(bit_shl)

Datum calculate_bit_shr(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
) {
  if (argc != 2 || !bitwise_integer(&args[0]))
    return bitwise_failure(fail_msg, "bit-shr", "expects an integer and a count");
  if (!bitwise_valid_count(&args[1]))
    return bitwise_failure(fail_msg, "bit-shr", "expects a u32 count from 0 to 31");

  uint32_t bits = bitwise_bits(&args[0].as.value);
  uint32_t count = args[1].as.value.as.u32;
  // Unsigned shifting always fills the high bits with zeros.
  bits >>= count;
  return bitwise_result(args[0].as.value.type, bits);
}

DEFINE_NUMERIC_RUNTIME_WRAPPER(bit_shr)

Datum calculate_bit_sar(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
) {
  if (argc != 2 || !bitwise_integer(&args[0]))
    return bitwise_failure(fail_msg, "bit-sar", "expects an integer and a count");
  if (args[0].as.value.type != TYPE_I32)
    return bitwise_failure(fail_msg, "bit-sar", "expects an i32 first argument");
  if (!bitwise_valid_count(&args[1]))
    return bitwise_failure(fail_msg, "bit-sar", "expects a u32 count from 0 to 31");

  uint32_t bits = bitwise_bits(&args[0].as.value);
  uint32_t count = args[1].as.value.as.u32;
  // Fill the vacated high bits with the original sign bit. The zero-count
  // case must not shift by the entire word width when constructing the mask.
  if (count != 0) {
    bool negative = (bits & (UINT32_C(1) << 31u)) != 0;
    bits >>= count;
    if (negative) bits |= UINT32_MAX << (32u - count);
  }
  return bitwise_result(args[0].as.value.type, bits);
}

DEFINE_NUMERIC_RUNTIME_WRAPPER(bit_sar)

Datum calculate_bit_rol(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
) {
  if (argc != 2 || !bitwise_integer(&args[0]))
    return bitwise_failure(fail_msg, "bit-rol", "expects an integer and a count");
  if (!bitwise_valid_count(&args[1]))
    return bitwise_failure(fail_msg, "bit-rol", "expects a u32 count from 0 to 31");

  uint32_t bits = bitwise_bits(&args[0].as.value);
  uint32_t count = args[1].as.value.as.u32;
  // Zero rotation is an identity; otherwise both shifts are within 1…31.
  if (count != 0) bits = (bits << count) | (bits >> (32u - count));
  return bitwise_result(args[0].as.value.type, bits);
}

DEFINE_NUMERIC_RUNTIME_WRAPPER(bit_rol)

Datum calculate_bit_ror(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
) {
  if (argc != 2 || !bitwise_integer(&args[0]))
    return bitwise_failure(fail_msg, "bit-ror", "expects an integer and a count");
  if (!bitwise_valid_count(&args[1]))
    return bitwise_failure(fail_msg, "bit-ror", "expects a u32 count from 0 to 31");

  uint32_t bits = bitwise_bits(&args[0].as.value);
  uint32_t count = args[1].as.value.as.u32;
  // Zero rotation is an identity; otherwise both shifts are within 1…31.
  if (count != 0) bits = (bits >> count) | (bits << (32u - count));
  return bitwise_result(args[0].as.value.type, bits);
}

DEFINE_NUMERIC_RUNTIME_WRAPPER(bit_ror)

Datum calculate_bit_cast(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
) {
  if (argc != 2) return bitwise_failure(fail_msg, "bit-cast", "expects two arguments");
  if (
    args[0].kind != SYM_VARIABLE ||
    args[0].as.value.type != TYPE_U32 ||
    args[0].as.value.as.u32 < TYPE_U32 ||
    args[0].as.value.as.u32 > TYPE_F32
  ) return bitwise_failure(fail_msg, "bit-cast", "expects a numeric u32 type identifier");
  if (
    args[1].kind != SYM_VARIABLE ||
    args[1].as.value.type < TYPE_U32 ||
    args[1].as.value.type > TYPE_F32
  ) return bitwise_failure(fail_msg, "bit-cast", "expects a numeric value");

  // Copy the object representation instead of converting its numeric value.
  // In particular, do not perform arithmetic on an arbitrary NaN payload.
  return bitwise_result(
    (ValueType)args[0].as.value.as.u32,
    bitwise_bits(&args[1].as.value)
  );
}

DEFINE_NUMERIC_RUNTIME_WRAPPER(bit_cast)

Datum calculate_host_endianness(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
) {
  (void)args;
  if (argc != 0) return bitwise_failure(fail_msg, "host-endianness", "expects no arguments");

  return bitwise_result(TYPE_U32, host_endianness());
}

DEFINE_NUMERIC_RUNTIME_WRAPPER(host_endianness)
