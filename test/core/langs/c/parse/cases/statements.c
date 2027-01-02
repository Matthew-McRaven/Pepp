// The second 'x' at file scope shares the entity of the first. A parameter and a local object each get a new entity.
char *x;
long returns_parameter(int, int x) { return x; }
void returns_nothing(void) { return; }
char *x;
void hides(void) { int x; }

// 'typeof' applied to an array parameter yields the adjusted pointer type (C23 6.7.2.5p4, footnote 157).
int adjusted(int a[3]) { return sizeof(typeof(a)); }

// Block scope accepts a non-constant initializer. A block's 'T' hides the typedef only until the '}'.
typedef char T;
int blocks(int x) {
  static_assert(sizeof(T) == 1);
  int y = x, *p = &y;
  {
    typedef long T;
    T z = *p;
    { int T = 1; return T; }
  }
  return sizeof(T);
  x = y;
  ;
}

// An 'else' binds to the nearest 'if' (C23 6.8.4.1p3).
void branches(int x, int y) {
  if (x) if (y) ; else x = 0;
}

// A loop body accepts 'continue', and 'break' in a nested block.
void loops(int x) {
  while (x) do { { break; } continue; } while (x);
  for (int i = 0; i < x; i++) continue;
  for (;;) break;
  for (x = 0; x;) ;
}

// Case values take the promoted type. A nested switch has its own cases, and a label may precede a declaration or '}'.
void switches(int x) {
  switch ((T)x) {
  case 1: if (x) case 4: break;
  default: switch (sizeof x) { case -1: case 1: default: break; }
  case 2: int w;
  case 3: U: }
}

// A typedef name may also be a label, which has its own name space (C23 6.2.3p1).
void jumps(void) {
  goto T;
  { inner: ; }
  T: goto inner;
}

// The AST keeps each evaluated 'typeof' operand and each variably modified typedef type.
void evaluated(int n, char (*p)[n], typeof(n++, p) q) {
  typeof(n++, p) r;
  typedef char row[n], (*rows)[n = 2];
  (void)(typeof(n++, p))sizeof(typeof((n++, p))[1]);
  sizeof(typeof((n++, *p)));
}
