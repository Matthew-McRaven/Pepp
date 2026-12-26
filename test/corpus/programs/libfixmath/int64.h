/* Modified for Pepp by Matthew McRaven on 2026-12-26, from libfixmath/int64.h of
   https://github.com/PetteriAimonen/libfixmath at commit 27afec42fc5c, under the MIT license in
   data/about/dep/libfixmath.txt. The first version of this file in Pepp's git history is the unmodified original.

   - Removed the implementation for FIXMATH_NO_64BIT, every function which fix16.c doesn't call, and the comment on
     division.
   - Removed the C++ language linkage and the #include directives. libfixmath.c defines the integer types. */

#ifndef __libfixmath_int64_h__
#define __libfixmath_int64_h__

// Arithmetic results must be representable in signed 64 bits.
// Signed right shifts and uint32_t-to-int32_t conversions use two's-complement semantics.
// Shift counts are -63..63; negative counts mean arithmetic right shift.
static inline  int64_t int64_const(int32_t hi, uint32_t lo) { return (int64_t)hi * 4294967296LL + lo; }
static inline uint32_t int64_lo(int64_t x) { return (x & ((1ULL << 32) - 1)); }

static inline int64_t int64_add(int64_t x, int64_t y)   { return (x + y);  }
static inline int64_t int64_sub(int64_t x, int64_t y)   { return (x - y);  }
static inline int64_t int64_shift(int64_t x, int8_t y) {
	if(y <= 0)
		return x >> -y;
	return (x * ((int64_t)1 << (y - 1))) * 2;
}

static inline int64_t int64_mul_i32_i32(int32_t x, int32_t y) { return ((int64_t)x * y);  }
static inline int64_t int64_mul_i64_i32(int64_t x, int32_t y) { return (x * y);  }

#endif
