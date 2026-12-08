#pragma once

#include <stdbool.h>

static inline int hex_digit(unsigned char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

// The caller must provide two available bytes. Do not consume subsequent digits.
static inline bool decode_hex_byte(const char *digits, char *result) {
  int high = hex_digit((unsigned char)digits[0]);
  int low = hex_digit((unsigned char)digits[1]);
  if (high < 0 || low < 0) return false;
  // The first digit represents the high nibble (base sixteen).
  *result = (char)(unsigned char)((high * 16) + low);
  return true;
}
