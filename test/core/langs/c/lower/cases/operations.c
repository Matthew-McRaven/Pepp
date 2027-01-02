extern int i;
extern char c;
extern long long wide;

// The signedness of the operands selects the operation, and the enumeration constant A prints as -3.
enum E { A = -3 };
int m(void) { return +(-8 >> 1) % 3 * 2 / 2 - 1 & 6 ^ 5 | A; }
unsigned r(void) { return ~7u / 2u % 4u >> 1; }

// A comparison yields an int, whatever its operands.
int compare(void) { return (1 < 2) + (3u >= 4u) + !5 + (1L == 2L) + !5L; }

// Compound assignment and ++ compute in the promoted type, then convert the result to the object's type.
void s(void) { i <<= wide; }
int k(void) { c += 300; int j = i++; return c + j + --i; }
