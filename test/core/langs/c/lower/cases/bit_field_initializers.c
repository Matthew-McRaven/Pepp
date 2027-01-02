struct s { int a : 3; unsigned b : 10; int c; };

// g.a and g.b share the first byte.
struct s g = {-3, 0x155, 9};
struct s h = {{}, 1};

// The store of l.a keeps the constant l.b.
int f(int x) {
  struct s l = {x, 0x155};
  return l.a;
}
