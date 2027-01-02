extern int x, (*fp)(int);
int f(int a, int b, int c), twice(int x), apply(int (*fp)(int));

// Lowering declares each used function without a definition, in order of first use, even e from inside a block.
int g(void) { int e(int); f(1, 2, 3); return e(4); }

// A void function has no result type, and a call of it has no result.
void v(void) { x = 1; return; }
int h(void) { v(); return x; }

// The call comes first, since the operands of += are unsequenced, and the target is loaded and stored once.
int k(void) { x += g(); return x; }

// Both twice and &twice give the address of twice. A designator used as a statement adds no instruction.
int m(void) { apply; return apply(twice) + apply(&twice); }

// Lowering evaluates the callee first. '*' adds no load, since its function designator decays back (C23 6.3.2.1p4).
int d(void) { return fp(x) + (**fp)(2) + (*twice)(3); }

// A record returned by a call is in memory, so its array member decays to an address.
struct pair {
  int first, second[2];
};
struct pair make(void);
int n(void) { return make().second[1]; }
