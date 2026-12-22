#include "bitwise-utils.h"
#include "byte-order.h"
#include "stdlib-bitwise-extras.h"

Datum calculate_bit_count(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
) {
  if (argc != 1 || !bitwise_integer(&args[0]))
    return bitwise_failure(fail_msg, "bit-count", "expects one integer argument");

  uint32_t bits = bitwise_bits(&args[0].as.value);
  // Clearing the lowest set bit each time counts only the set bits.
  uint32_t count = 0;
  while (bits != 0) {
    bits &= (bits - 1u);
    count++;
  }
  return bitwise_result(TYPE_U32, count);
}

DEFINE_NUMERIC_RUNTIME_WRAPPER(bit_count)

Datum calculate_bit_clz(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
) {
  if (argc != 1 || !bitwise_integer(&args[0]))
    return bitwise_failure(fail_msg, "bit-clz", "expects one integer argument");

  uint32_t bits = bitwise_bits(&args[0].as.value);
  // Zero has 32 zero bits; the mask walks from the relevant end.
  uint32_t count = 0;
  for (uint32_t mask = UINT32_C(1) << 31u; mask != 0; mask >>= 1u) {
    if ((bits & mask) != 0) break;
    count++;
  }
  return bitwise_result(TYPE_U32, count);
}

DEFINE_NUMERIC_RUNTIME_WRAPPER(bit_clz)

Datum calculate_bit_ctz(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
) {
  if (argc != 1 || !bitwise_integer(&args[0]))
    return bitwise_failure(fail_msg, "bit-ctz", "expects one integer argument");

  uint32_t bits = bitwise_bits(&args[0].as.value);
  // Zero has 32 zero bits; the mask walks from the relevant end.
  uint32_t count = 0;
  for (uint32_t mask = UINT32_C(1); mask != 0; mask <<= 1u) {
    if ((bits & mask) != 0) break;
    count++;
  }
  return bitwise_result(TYPE_U32, count);
}

DEFINE_NUMERIC_RUNTIME_WRAPPER(bit_ctz)

Datum calculate_bit_test(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
) {
  if (argc != 2 || !bitwise_integer(&args[0]))
    return bitwise_failure(fail_msg, "bit-test", "expects an integer and an index");
  if (!bitwise_valid_count(&args[1]))
    return bitwise_failure(fail_msg, "bit-test", "expects a u32 index from 0 to 31");

  uint32_t bits = bitwise_bits(&args[0].as.value);
  // Index zero denotes the least significant bit.
  uint32_t mask = UINT32_C(1) << args[1].as.value.as.u32;
  return bitwise_result(TYPE_U32, (bits & mask) != 0);
}

DEFINE_NUMERIC_RUNTIME_WRAPPER(bit_test)

Datum calculate_bit_set(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
) {
  if (argc != 2 || !bitwise_integer(&args[0]))
    return bitwise_failure(fail_msg, "bit-set", "expects an integer and an index");
  if (!bitwise_valid_count(&args[1]))
    return bitwise_failure(fail_msg, "bit-set", "expects a u32 index from 0 to 31");

  uint32_t bits = bitwise_bits(&args[0].as.value);
  // Index zero denotes the least significant bit.
  uint32_t mask = UINT32_C(1) << args[1].as.value.as.u32;
  return bitwise_result(args[0].as.value.type, bits | mask);
}

DEFINE_NUMERIC_RUNTIME_WRAPPER(bit_set)

Datum calculate_bit_clear(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
) {
  if (argc != 2 || !bitwise_integer(&args[0]))
    return bitwise_failure(fail_msg, "bit-clear", "expects an integer and an index");
  if (!bitwise_valid_count(&args[1]))
    return bitwise_failure(fail_msg, "bit-clear", "expects a u32 index from 0 to 31");

  uint32_t bits = bitwise_bits(&args[0].as.value);
  // Index zero denotes the least significant bit.
  uint32_t mask = UINT32_C(1) << args[1].as.value.as.u32;
  return bitwise_result(args[0].as.value.type, bits & ~mask);
}

DEFINE_NUMERIC_RUNTIME_WRAPPER(bit_clear)

Datum calculate_bit_toggle(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
) {
  if (argc != 2 || !bitwise_integer(&args[0]))
    return bitwise_failure(fail_msg, "bit-toggle", "expects an integer and an index");
  if (!bitwise_valid_count(&args[1]))
    return bitwise_failure(fail_msg, "bit-toggle", "expects a u32 index from 0 to 31");

  uint32_t bits = bitwise_bits(&args[0].as.value);
  // Index zero denotes the least significant bit.
  uint32_t mask = UINT32_C(1) << args[1].as.value.as.u32;
  return bitwise_result(args[0].as.value.type, bits ^ mask);
}

DEFINE_NUMERIC_RUNTIME_WRAPPER(bit_toggle)

Datum calculate_bit_reverse(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
) {
  if (argc != 1 || !bitwise_integer(&args[0]))
    return bitwise_failure(fail_msg, "bit-reverse", "expects one integer argument");

  uint32_t bits = bitwise_bits(&args[0].as.value);
  // Read bits from the low end and insert them at the opposite end.
  uint32_t reversed = 0;
  for (uint32_t i = 0; i < 32u; ++i) {
    reversed = (reversed << 1u) | (bits & 1u);
    bits >>= 1u;
  }
  return bitwise_result(args[0].as.value.type, reversed);
}

DEFINE_NUMERIC_RUNTIME_WRAPPER(bit_reverse)

Datum calculate_bit_bswap(
  const Datum *args,
  size_t argc,
  char (*fail_msg)[ERR_MSG_SIZE]
) {
  if (argc != 1 || !bitwise_integer(&args[0]))
    return bitwise_failure(fail_msg, "bit-bswap", "expects one integer argument");

  uint32_t bits = bitwise_bits(&args[0].as.value);
  return bitwise_result(args[0].as.value.type, byte_swap_u32(bits));
}

DEFINE_NUMERIC_RUNTIME_WRAPPER(bit_bswap)
