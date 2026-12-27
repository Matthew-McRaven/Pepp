/* Modified for Pepp by Matthew McRaven on 2026-12-26, from libfixmath/fix16.c of
   https://github.com/PetteriAimonen/libfixmath at commit 27afec42fc5c, under the MIT license in
   data/about/dep/libfixmath.txt. The first version of this file in Pepp's git history is the unmodified original.

   - Removed every function except fix16_mul, clz, fix16_div, fix16_mod, fix16_lerp8 and fix16_lerp16.
   - Removed the options FIXMATH_NO_64BIT, FIXMATH_OPTIMIZE_8BIT and FIXMATH_NO_HARD_DIVISION, and the implementations
     of fix16_mul, fix16_div and fix16_mod which these options select.
   - Removed the macro clz, which calls __builtin_clzl under GCC. */

#include "fix16.h"
#include "int64.h"

/* 64-bit implementation for fix16_mul. Fastest version for e.g. ARM Cortex M3.
 * Performs a 32*32 -> 64bit multiplication. The middle 32 bits are the result,
 * bottom 16 bits are used for rounding, and upper 16 bits are used for overflow
 * detection.
 */
fix16_t fix16_mul(fix16_t inArg0, fix16_t inArg1)
{
	int64_t product = (int64_t)inArg0 * inArg1;
	
	#ifndef FIXMATH_NO_OVERFLOW
	// The upper 17 bits should all be the same (the sign).
	uint32_t upper = (product >> 47);
	#endif
	
	if (product < 0)
	{
		#ifndef FIXMATH_NO_OVERFLOW
		if (~upper)
				return fix16_overflow;
		#endif
		
		#ifndef FIXMATH_NO_ROUNDING
		// This adjustment is required in order to round -1/2 correctly
		product--;
		#endif
	}
	else
	{
		#ifndef FIXMATH_NO_OVERFLOW
		if (upper)
				return fix16_overflow;
		#endif
	}
	
	#ifdef FIXMATH_NO_ROUNDING
	return product >> 16;
	#else
	fix16_t result = product >> 16;
	result += (product & 0x8000) >> 15;
	
	return result;
	#endif
}

/* 32-bit implementation of fix16_div. Fastest version for e.g. ARM Cortex M3.
 * Performs 32-bit divisions repeatedly to reduce the remainder. For this to
 * be efficient, the processor has to have 32-bit hardware division.
 */
static uint8_t clz(uint32_t x)
{
	uint8_t result = 0;
	if (x == 0) return 32;
	while (!(x & 0xF0000000)) { result += 4; x <<= 4; }
	while (!(x & 0x80000000)) { result += 1; x <<= 1; }
	return result;
}

fix16_t fix16_div(fix16_t a, fix16_t b)
{
	// This uses a hardware 32/32 bit division multiple times, until we have
	// computed all the bits in (a<<17)/b. Usually this takes 1-3 iterations.
	
	if (b == 0)
			return fix16_minimum;
	
    uint32_t remainder = fix_abs(a);
    uint32_t divider = fix_abs(b);
    // Keep the guard and overflow bits without requiring native 64-bit integers.
    int64_t quotient = int64_const(0, 0);
    int bit_pos = 17;

	// Kick-start the division a bit.
	// This improves speed in the worst-case scenarios where N and D are large
	// It gets a lower estimate for the result by N/(D >> 17 + 1).
	// Keep the fractional seed product for an exact final correction.
	uint32_t seed_low = 0;
	if (divider & 0xFFF00000)
	{
		uint32_t shifted_div = ((divider >> 17) + 1);
        uint32_t seed = remainder / shifted_div;
        quotient = int64_const(0, seed);
        // The seed fits in int32_t, while divider can be 0x80000000.
        int64_t tmp = int64_mul_i64_i32(int64_const(0, divider), seed);
        seed_low = int64_lo(tmp) & 0x1FFFFu;
        remainder -= int64_lo(int64_shift(tmp, -17));
    }

	// If the divider is divisible by 2^n, take advantage of it.
	while (!(divider & 0xF) && bit_pos >= 4)
	{
		divider >>= 4;
		bit_pos -= 4;
	}
	seed_low >>= 17 - bit_pos;

	while (remainder && bit_pos >= 0)
	{
		// Shift remainder as much as we can without overflowing
		int shift = clz(remainder);
		if (shift > bit_pos) shift = bit_pos;
		remainder <<= shift;
		bit_pos -= shift;
		
		uint32_t div = remainder / divider;
        remainder = remainder % divider;
        int64_t shifted = int64_const(0, div);
        if (bit_pos) shifted = int64_shift(shifted, bit_pos);
        quotient = int64_add(quotient, shifted);

		#ifndef FIXMATH_NO_OVERFLOW
		if (div & ~(0xFFFFFFFF >> bit_pos))
				return fix16_overflow;
		#endif
		
		remainder <<= 1;
		bit_pos--;
	}
	
	// The loop leaves twice the residual; subtract the seed fraction.
	if ((remainder >> 1) < seed_low) quotient = int64_sub(quotient, int64_const(0, 1));

	#ifndef FIXMATH_NO_ROUNDING
	// Quotient is always positive so rounding is easy
	quotient = int64_add(quotient, int64_const(0, 1));
	#endif

	fix16_t result = int64_lo(int64_shift(quotient, -1));
	
	// Figure out the sign of the result
	if ((a ^ b) & 0x80000000)
	{
		#ifndef FIXMATH_NO_OVERFLOW
		if (result == fix16_minimum)
				return fix16_overflow;
		#endif
		
		result = -(uint32_t)result;
	}
	
	return result;
}

fix16_t fix16_mod(fix16_t x, fix16_t y)
{
		/* Note that in C90, the sign of result of the modulo operation is
		 * undefined. in C99, it's the same as the dividend (aka numerator).
		 */
		/* fix16_minimum % -1 overflows, although x % -1 is always zero. */
		if (y == -1)
			return 0;
		x %= y;

	return x;
}

fix16_t fix16_lerp8(fix16_t inArg0, fix16_t inArg1, uint8_t inFract)
{
	int64_t tempOut = int64_mul_i32_i32(inArg0, (((int32_t)1 << 8) - inFract));
	tempOut = int64_add(tempOut, int64_mul_i32_i32(inArg1, inFract));
	tempOut = int64_shift(tempOut, -8);
	return (fix16_t)int64_lo(tempOut);
}

fix16_t fix16_lerp16(fix16_t inArg0, fix16_t inArg1, uint16_t inFract)
{
	int64_t tempOut = int64_mul_i32_i32(inArg0, (((int32_t)1 << 16) - inFract));
	tempOut = int64_add(tempOut, int64_mul_i32_i32(inArg1, inFract));
	tempOut = int64_shift(tempOut, -16);
	return (fix16_t)int64_lo(tempOut);
}
