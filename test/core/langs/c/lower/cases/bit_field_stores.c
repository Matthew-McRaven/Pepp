struct s { int a : 3; unsigned b : 5; int c : 8; };
struct t { char c; int e : 12; };
struct n { long long h : 16; };
extern volatile struct t v;

// p->a keeps the low 3 bits of 5, so the assignment yields -3.
int assign_value(struct s *p) { return p->a = 5; }

// p->c fills its byte, so the store needs no load.
void fill_byte(struct s *p, int x) { p->c = x; }

// As in GCC, load the storage of the volatile v.e once to read it and again to write it.
void add_volatile(void) { v.e += 1; }

// No Ext sign-extends the low 16 bits of an i64, so two shifts do.
long long assign_wide(struct n *p, long long x) { return p->h = x; }
