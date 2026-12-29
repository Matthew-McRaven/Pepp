// Lowering rounds the address of an object with an extended alignment, since no alloc is aligned above max_align.
struct wide {
  _Alignas(16) char bytes[2];
};
struct wide make(void);

// Only 'a' needs rounding, which precedes the first store.
int local(void) {
  _Alignas(16) int a = 1;
  int b = 2;
  return a + b;
}

// The initializer's data object is only the source of a blit, so max_align bounds its alignment.
void initializer(void) { struct wide w = {{1, 2}}; }

// max_align bounds the alignment of an argument's or result's memory. Lowering copies a parameter, or an rvalue whose
// array member is used.
void assignment(struct wide *w) { *w = make(); }
int parameter(struct wide w) { return w.bytes[1]; }
int result(void) { return make().bytes[1]; }
int argument(__builtin_va_list list) { return __builtin_va_arg(list, struct wide).bytes[1]; }
