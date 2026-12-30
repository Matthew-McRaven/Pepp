// Only Pep/10 fills a class with a _BitInt(16), so only RV32 extends its sum, quotient and negation.
_BitInt(16) even(_BitInt(16) a, _BitInt(16) b) { return -((a + b) / b >> 1); }
unsigned _BitInt(7) odd(unsigned _BitInt(7) a) { return ~(a << 2) ^ a % a; }

// A conversion extends again only if the destination cannot hold every source value.
_BitInt(24) convert(int i) { return (_BitInt(9))i; }

// An unnamed argument narrower than int widens to fill its slot.
int unnamed(...) {
  __builtin_va_list list;
  __builtin_va_start(list);
  return __builtin_va_arg(list, _BitInt(8)) + unnamed((_BitInt(8))1);
}
