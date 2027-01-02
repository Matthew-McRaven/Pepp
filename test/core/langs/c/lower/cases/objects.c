extern int g;
extern volatile int out;
int ga[3];

// a = b = g reads g once and stores it to b, then to a.
int h(void) { int a, b; a = b = g; return a; }

// Lowering drops x = 2 but keeps the slot of x. m, neither void nor main, ends with ret undef.
int main(void) { int x; return 1; x = 2; }
int m(void) { }

// Only the store to out is {volatile}. A void function ends with a plain ret.
void set(void) { g = 1; out = g; }
int *addr(void) { return &g; }

// An array decays to its slot or symbol without a load, and '&ga' yields the same symbol.
int sum(void) { int la[2]; la[1] = 5; return la[1] + ga[2]; }
int (*whole(void))[3] { return &ga; }

// A volatile copy includes padding. '*x = v = *y' does not read v, and 'v;' reads it once.
struct pair {
  char c;
  int i;
};
volatile struct pair v;
void assign(struct pair *x, struct pair *y) {
  *x = v = *y;
  v;
}

// A temporary collects the elements, and then one copy writes the object.
void initialize(int n) { volatile int elements[2] = {n, 1}; }
