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

// On Pep/10, the record has 6 bytes, so p->a takes a 4-byte and a 2-byte store.
struct u { unsigned long long a : 48; };
void split(struct u *p, unsigned long long x) { p->a = x; }

// Under #pragma pack, p->b crosses a boundary and spans 9 bytes, so it takes an 8-byte and a 1-byte store.
#pragma pack(1)
struct packed { unsigned char a : 5; long long b : 62; };
#pragma pack()
void split_nine_bytes(struct packed *p, long long x) { p->b = x; }
