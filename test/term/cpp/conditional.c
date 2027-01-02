#define ZERO 0
#define ONE 1
#if (2 + 3 * 4) == 14 && -1 < 0 && -1 > 0u && (0 ? 1 / 0 : 1)
arith
#endif
#if 0x10 >> 2 == 4 && 07 + 0b11 == 10 && 'a' == 97 && ~0 == -1
literals
#endif
#if defined(ZERO) && !defined UNDEF && UNDEF == 0 && !false
defined
#endif
#ifdef UNDEF
no
#elifdef ONE
elifdef
#else
no
#endif
#ifndef ONE
no
#elifndef UNDEF
elifndef
#endif
#if 0
#garbage directive
#elif ONE - 1
no
#else
else
#endif
