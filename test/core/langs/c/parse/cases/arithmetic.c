// A long wider than int holds every unsigned int. Otherwise both operands convert to unsigned long (C23 6.3.1.8p1).
int compared = 1u < 2L;
long widened = 1 + 2L;
int shifted = 1 << 2L;

// An unsigned 16-bit field promotes to int only if int is wider. A _BitInt field keeps its type (C23 6.3.1.1p2).
struct {
  unsigned u : 16;
  _BitInt(7) b : 2;
} fields;
void promotions(short sh) {
  -fields.u;
  -fields.b;
  -sh;
}
