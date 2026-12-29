int size(int);

// Entry evaluates each parameter's sizes and typeof operand after storing all parameters (C23 6.7.2.5p4, 6.9.1p10).
void parameters(int n, char a[size(1)], char (*b)[size(2)], typeof(size(3), b) c) {}

// Each declarator evaluates its sizes and 'typeof' operand once. A constant 'sizeof' and '_Alignof' evaluate nothing.
int places(void *p, __builtin_va_list list) {
  typedef char row[size(1)];
  row *a = p, *b = p;
  static char (*c)[size(2)];
  typeof(size(3), a) d, e;
  auto f = (size(4), (char(*)[size(5)])p);
  (char(*)[size(6)]){};
  __builtin_va_arg(list, char(*)[size(7)]);
  sizeof(char(*)[size(0)]);
  _Alignof(char[size(0)]);
  return sizeof *f == sizeof(char[size(8)]);
}

// Also evaluate the sizes of a cast in an initializer list, a function designator in 'typeof' and an unused typedef.
void initializer(void *p) {
  char (*list[2])[1] = {(char(*)[size(1)])0};
  char (*(*get)(void))[size(2)];
  typeof(*get) *copy;
  typedef char unused[size(3)];
}

// The size of a row scales an index, a difference and a 'sizeof'.
int rows(int n, short (*a)[3][n], int i) { return &a[i] - a + sizeof *a; }
