struct s { int a : 3; unsigned b : 5; int c : 8; long d : 5; };
struct t { char c; int e : 12; };
struct w { int x; long long y : 40; };
struct u { _Bool b : 1; unsigned n : 4; };
extern volatile struct t v;
struct u h(void);

// Pep/10 allocates from the most significant bit, so p->a takes only an arithmetic shift there and p->b only a mask.
int f(struct s *p) { return p->a + p->b + p->c; }

// On Pep/10, a whole long at p->d would pass the end of the record.
long l(struct s *p) { return p->d; }

// On RV32, v.e crosses a 2-byte boundary, so its load is 4 bytes wide.
int g(void) { return v.e; }

// On Pep/10, 8 bytes starting at p->y pass the end of the record, so the load starts at p->x.
long long q(struct w *p) { return p->y; }

int r(void) { return h().n; }

// The record has 7 bytes, so two 4-byte loads read p->a, both including its fourth byte.
#pragma pack(1)
struct x { long long a : 53; };
#pragma pack()
long long split(struct x *p) { return p->a; }
