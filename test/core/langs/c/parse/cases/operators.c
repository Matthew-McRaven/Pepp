// Multiplication binds tighter than addition, and subtraction groups to the left.
int sum = 1 + 2 * 3, difference = 8 - 3 - 2;
// A unary operator binds tighter than a binary operator. '!' yields int.
int flipped = ~1u, negated = !2L, mixed = -1 + 2;

// Conditionals group to the right, and the middle operand takes a whole conditional.
int nested = 1 ? 2 : 3 ? 4 : 5, inside = 1 ? 2 ? 3 : 4 : 5;

struct P {
  int x;
  struct {
    union {
      char c;
      long deep;
    };
  };
} s, make(void);
const struct P t;
int fn(void);

// Reading a const object gives an unqualified rvalue.
void reads(const int cn, const struct P *cp) {
  -cn;
  s.x;
  cp->deep;
  make().x;
}

// Integer operands convert to their common type. A null pointer constant takes the other operand's pointer type.
void conditionals(int *ip, int (*fp)(void), typeof(nullptr) n) {
  0 ? 1 : 2L;
  1 ? ip : 0;
  1 ? (void *)0 : ip;
  1 ? fp : (void *)0;
  1 ? fn : fp;
  1 ? s : t;
  1 ? n : ip;
  1 ? nullptr : n;
  1 ? (void *)0 : n;
}

void nullptr_operands(int *ip, typeof(nullptr) n) {
  n == 0;
  0 != n && n == n && n == (void *)0;
  nullptr == (ip ? ip : nullptr);
  nullptr && 1;
  !nullptr;
  (_Bool)n;
  (typeof(n))nullptr;
  (int *)nullptr;
}

// '=' groups to the right. '+=' computes in the common type, and '<<=' in the promoted type of its left operand.
void assignments(int one, short sh) {
  one = 2;
  one += 3 * 2;
  sh <<= 1L;
  sh += 5L;
  one = sh = 3;
  s = t;
}

void increments(int one, short sh, int *ip) {
  ++one;
  sh--;
  ip++;
}

// A comma yields its converted right operand and groups to the left.
void commas(int one, short sh) {
  1, 2L;
  one, sh, 3;
  1, one;
  1 ? 2, 3L : 4;
}
