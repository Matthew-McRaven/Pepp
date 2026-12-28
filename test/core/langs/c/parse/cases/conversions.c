// An initializer converts to the type of its object.
int one, mat[3], *x[3];
int fn(void);
int **decayed = x;
long narrowed = (unsigned char)300;
int *from_constant = (int *)1, *from_void = (void *)&one, *in_parentheses = (&one);
const void *to_void = &one;

// A cast decays its operand, yields an unqualified rvalue, binds tighter than a binary operator, and groups right.
void casts(short sh) {
  1, x;
  1, fn;
  (const long)one + 1;
  (int)(short)-sh;
  one ? (void)0 : (void)1;
  (long)mat;
  (char *)one;
}

// '&' does not convert its operand. '*' yields an lvalue, a function designator, or an rvalue for void.
void pointers(int *pa, void *volatile *v) {
  &one;
  &pa;
  &fn;
  *fn;
  &*&mat;
  *pa;
  **x + 1;
  **v;
  &**v;
}

// Arithmetic decays an array operand. A subscript is the indirection of a sum with the pointer on either side.
void arithmetic(int *pa, short sh) {
  mat + 1;
  *(x + 1);
  pa -= sh;
  mat - mat;
  mat[1];
  1 [mat];
  x[1][2];
  &mat[1];
}

// An argument converts to its parameter's type, and a trailing argument is promoted.
void calls(int take(long, int *), int vary(int, ...), int (*table[])(void), short sh, float fl, int *ip) {
  int same(long, int *);
  fn();
  same(sh, 0);
  (*take)(1, ip);
  take(1L, ip);
  vary(1, sh, fl, ip);
  table[1]();
}

// A null pointer constant converts to the pointer type of the other operand. '!' and '?' accept a pointer.
void comparisons(int *pa, int (*pd)(void)) {
  pa == 0;
  0 == pa;
  pd == (void *)0;
  !pa;
  mat ? 1 : 2;
}
