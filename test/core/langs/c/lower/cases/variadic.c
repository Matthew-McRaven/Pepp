struct triple { char bytes[3]; };

// C23 needs no named parameter. va_arg of a record yields the address of its slot.
int record(...) {
  __builtin_va_list list;
  __builtin_va_start(list);
  struct triple t = __builtin_va_arg(list, struct triple);
  __builtin_va_end(list);
  return t.bytes[2];
}

// On RV32, a long long argument starts at a multiple of 8.
long long scalars(int n, ...) {
  __builtin_va_list list, copy;
  __builtin_va_start(list, n);
  __builtin_va_copy(copy, list);
  return __builtin_va_arg(list, int) + __builtin_va_arg(copy, long long);
}

// The signature of a call has a parameter for each unnamed argument.
int call(struct triple t, char c) { return record(t, c, "s") + (int)scalars(1, 2LL); }
