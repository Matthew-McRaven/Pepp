extern int *p, *q, i;
extern volatile int *out;

// 0 and nullptr need no conversion. Each *p reloads p from its slot, then accesses memory through that value.
int e(void) { int x = 1; int *p = 0, *q = nullptr; p = &x; *p = *p + 1; return x; }

// Pointers compare as unsigned values, and a pointer branches like an integer.
int c(void) { return p ? p < q : !q; }

// &*p yields p without a load through it.
int *a(void) { return &*p; }

// A store through a pointer to volatile is volatile, but the load of the pointer is not.
void v(void) { *out = 1; }

// '*' on a pointer to void evaluates its operand and loads nothing.
void w(int flag, void *(*get)(void)) { flag ? *get() : (void)0; }

// p[i] is *(p + i), so lowering multiplies the index by the size of int.
int g(void) { return p[i]; }

// Lowering folds each constant offset, so p += 2 adds twice the size of int, while p++ and + 1 add it once.
int *s(void) { p += 2; return p++ + 1; }
