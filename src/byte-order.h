#pragma once

#include <limits.h>
#include <stdint.h>

static_assert(CHAR_BIT == 8, "Byte order operations require 8-bit bytes");

typedef enum {
  BYTE_ORDER_LE = 1,
  BYTE_ORDER_BE = 2,
} ByteOrder;

static inline ByteOrder host_endianness(void) {
  // Lispico supports little- and big-endian hosts with matching integer and float byte order.
  const uint32_t word = 1u;
  return *(const unsigned char *)&word == 1u ? BYTE_ORDER_LE : BYTE_ORDER_BE;
}

static inline uint32_t byte_swap_u32(uint32_t bits) {
  return (
    (bits << 24u) |
    ((bits & 0x0000FF00u) << 8u) |
    ((bits & 0x00FF0000u) >> 8u) |
    (bits >> 24u)
  );
}
