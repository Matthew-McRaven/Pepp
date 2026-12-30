struct s { int a : 3; unsigned b : 5; int c : 8; long d : 5; };
struct t { char c; int e : 12; };
struct w { int x; long long y : 40; };
struct u { _Bool b : 1; unsigned n : 4; };
extern volatile struct t v;
struct u h(void);

// Pep/10 allocates from the most significant bit, so p->a takes only an arithmetic shift there and p->b only a mask.
int f(struct s *p) { return p->a + p->b + p->c; }

// p->d has type long, but its load reads one byte.
long l(struct s *p) { return p->d; }

// On RV32, v.c is in the byte before v.e, so the 2-byte load of v.e is unaligned.
int g(void) { return v.e; }

// p->y has 5 bytes, so it takes a 4-byte and a 1-byte load.
long long q(struct w *p) { return p->y; }

int r(void) { return h().n; }

// The loads of p->b leave out the fourth byte, which holds only p->c.
struct z { long a : 4, b : 20, c : 8; };
long load_own_bytes(volatile struct z *p) { return p->b; }

// The record has 7 bytes, so two 4-byte loads read p->a, both including its fourth byte.
#pragma pack(1)
struct x { long long a : 53; };
#pragma pack()
long long split(struct x *p) { return p->a; }
