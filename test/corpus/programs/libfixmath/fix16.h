/* Modified for Pepp by Matthew McRaven on 2026-12-26, from libfixmath/fix16.h of
   https://github.com/PetteriAimonen/libfixmath at commit 27afec42fc5c, under the MIT license in
   data/about/dep/libfixmath.txt. The first version of this file in Pepp's git history is the unmodified original.

   - Removed every declaration and macro which fix16.c doesn't use, including the conversions from and to float and
     double.
   - Removed the attributes of the functions, the C++ language linkage and the #include directives. libfixmath.c defines
     the integer types. */

#ifndef __libfixmath_fix16_h__
#define __libfixmath_fix16_h__

typedef int32_t fix16_t;

static const fix16_t fix16_minimum  = 0x80000000; /*!< the minimum value of fix16_t */
static const fix16_t fix16_overflow = 0x80000000; /*!< the value used to indicate overflows when FIXMATH_NO_OVERFLOW is not specified */

/*! Multiplies the two given fix16_t's and returns the result.
*/
extern fix16_t fix16_mul(fix16_t inArg0, fix16_t inArg1);

/*! Divides the first given fix16_t by the second and returns the result.
*/
extern fix16_t fix16_div(fix16_t inArg0, fix16_t inArg1);

/*! Divides the first given fix16_t by the second and returns the result.
*/
extern fix16_t fix16_mod(fix16_t x, fix16_t y);

/*! Returns the linear interpolation: (inArg0 * (1 - inFract)) + (inArg1 * inFract)
*/
extern fix16_t fix16_lerp8(fix16_t inArg0, fix16_t inArg1, uint8_t inFract);
extern fix16_t fix16_lerp16(fix16_t inArg0, fix16_t inArg1, uint16_t inFract);

static inline uint32_t fix_abs(fix16_t in)
{
    if(in == fix16_minimum)
    {
        // minimum negative number has same representation as
        // its absolute value in unsigned
        return 0x80000000;
    }
    else
    {
        return ((in >= 0)?(in):(-in));
    }
}

#endif
