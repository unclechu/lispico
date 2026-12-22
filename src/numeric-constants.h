#pragma once

#include <float.h>
#include <stdint.h>

#include "byte-order.h"

// A single declaration of each numeric constant supplies both the runtime
// symbol registration and the parser’s immutable initial definitions.
#define NUMERIC_BOUNDARY_CONSTANTS(ADD) \
  ADD("u32-min", TYPE_U32, u32, 0u) \
  ADD("u32-max", TYPE_U32, u32, UINT32_MAX) \
  ADD("i32-min", TYPE_I32, i32, INT32_MIN) \
  ADD("i32-max", TYPE_I32, i32, INT32_MAX) \
  ADD("f32-min", TYPE_F32, f32, -FLT_MAX) \
  ADD("f32-max", TYPE_F32, f32, FLT_MAX) \
  ADD("f32-min-positive", TYPE_F32, f32, FLT_MIN) \
  ADD("f32-true-min", TYPE_F32, f32, FLT_TRUE_MIN) \
  ADD("f32-epsilon", TYPE_F32, f32, FLT_EPSILON)

#define BYTE_ORDER_CONSTANTS(ADD) \
  ADD("byte-order-le", TYPE_U32, u32, BYTE_ORDER_LE) \
  ADD("byte-order-be", TYPE_U32, u32, BYTE_ORDER_BE)

#define MATHEMATICAL_CONSTANTS(ADD) \
  ADD("pi", TYPE_F32, f32, 3.14159265358979323846f) \
  ADD("e", TYPE_F32, f32, 2.71828182845904523536f)
