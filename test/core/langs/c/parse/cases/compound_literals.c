struct Pt {
  int x, y;
};
// Outside a function, a compound literal without 'thread_local' has static storage duration (C23 6.5.2.5p4, 6.2.4p3).
int *decayed = (int[]){1, 2}, *addressed = &(int){3}, *is_static = (static int[]){1};
unsigned size = sizeof(thread_local int[]){2};
auto file_literal = &(int){4};

void automatic(int n) {
  int member = ((struct Pt){.x = 7}).x;
  unsigned size = sizeof(int[]){1, 2, 3};
  int *not_constant = (int[]){n, 3};
  int aligned = (_Alignas(8) int){1};
  int subscripted = (int[]){1, 2}[1], postfix = (int){1}++, prefix = ++(int){1};
  auto block_literal = &(int){5};
}

void storage_classes(void) {
  static int *static_pointer = (static int[]){1};
  int *is_static = (static int[]){1, 2}, *is_thread = (static thread_local int[]){7};
  int is_register = (register int){5}, is_constexpr = (constexpr static int){1};
  static_assert((constexpr int){3} == 3);
  enum { E = (constexpr int){4} };
  static_assert((constexpr struct Pt){5}.x == 5);
}
