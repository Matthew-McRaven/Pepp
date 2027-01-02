// A later declaration, even the defining one, does not change internal linkage.
static int f(void); int f(void) { return 1; }
static int s; extern int s; int h(void) { return f() + s; }
inline int g(void); inline int g(void) { return 2; }

// The later 'extern' declaration makes the definition of k external.
inline int k(void) { return 3; } extern int k(void);
static inline int m(void) { return 4; }

// The later declaration makes the definition of i noinline.
int i(void) { return 5; } int i(void) __attribute__((noinline));

constexpr int c = 6; static constexpr int d = 7; thread_local int th = 8;

// Each static local is a data object of its function. The inner n of b becomes b.n.1.
int a(void) { static int n = 1; return ++n; }
int b(void) { static int n; static int *p = &n; { static int n = 2; } return *p; }
int e(void) { extern int x; return x; }
