// 'sizeof' and 'alignof' give a size_t. An array operand of 'sizeof' does not decay.
typedef int *Row[2];
const restrict Row row;
int one;

unsigned long sizes[] = {
    sizeof(int (*)[3]), sizeof row, alignof(long), sizeof(Row) * 2, sizeof(one) + 1,
};

// '__builtin_offsetof' gives a size_t. Its designator reaches into anonymous members and arrays.
struct Outer {
  char tag;
  struct { long inner; };
  struct { char pair[2]; long last; } rows[3];
};
char offsets[__builtin_offsetof(struct Outer, rows[1 + 1].last)];
unsigned long inner = __builtin_offsetof(struct Outer, inner), end = __builtin_offsetof(struct Outer, rows[3]);
