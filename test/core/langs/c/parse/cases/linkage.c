// A block-scope 'extern' redeclares the visible 'w', but each static local 's' is a new object (C23 6.2.2p4, p6).
static _Alignas(8) int w;
int *a = &w;
void f(void) { extern int w; static int s = 1, *p = &w; int g(void); }
void h(void) { static int s; }
void i(void) { extern int x; }
int x = 1;

// An object without a definition gets one at the end of the file, with one element for an unknown size (C23 6.9.2p2).
int t;
int t;
int t = 1;
int e[];
int b[];
int b[3];

thread_local int th = 1;
thread_local int tt;
void j(void) { static thread_local int st = 1; auto int au; extern thread_local int th; }

inline void twice(void) {}
inline inline void again(void) {}
static inline void si(void);
_Noreturn void quit(void);
void k(void) { inline void local(void); }
void local(void) {}

// The strictest alignment applies, and 0 has no effect.
alignas(double) char ad = 0;
_Alignas(2) _Alignas(4096) _Alignas(0) char am = 0;
_Alignas(0) int az = 0;
_Alignas(8) extern int al;
_Alignas(8) int al = 1;
int al;
struct M {
  char c;
  _Alignas(8) char d;
};
static_assert(sizeof(struct M) == 16);
static_assert(alignof(struct M) == 8);
