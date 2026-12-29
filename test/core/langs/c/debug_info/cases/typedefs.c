typedef unsigned int u16;
typedef unsigned int u16;
typedef const u16 fixed;
typedef struct { u16 x, bits : 3; struct { u16 inner; }; } point;
typedef u16 row[2];
typedef int open[];
typedef fixed callback(fixed, point *); // Drops the const of fixed.
typedef struct node node;
struct node { node *next; };
typedef void nothing;

// A tentative definition takes the typedef names of the last declaration and the size given by any declaration.
u16 sized[4];
u16 sized[];
point origin;
node list;
volatile fixed both = 1;
const row rows[3] = {};
u16 counted[] = {1, 2, 3};
// The initializer completes the array, so the entry describes the array without the typedef name.
open completed = {1, 2};
nothing *pointer = 0;
constexpr u16 constant = 1;
typeof(u16) from_type_name = 1;
typeof_unqual(const u16) unqualified = 1;
typeof_unqual(fixed) replaced = 1;
// Unlike GCC and Clang, Pepp drops the typedef names from the type of an expression.
typeof(from_type_name) from_expression = 1;
auto inferred = (u16)1;
callback declared;
u16 use(callback function, const row array, fixed value, u16) {
  typedef u16 local;
  static local count;
  { typedef point local; static local other; count += other.x; }
  return function(array[0], &origin) + value + count + declared(0, 0);
}
// A variable length array gets no count, and the slot for a typedef's array size gets no entry.
int variadic(int n, ...) {
  typedef char buffer[n];
  static buffer *lines;
  static __builtin_va_list args;
  return lines[1] - lines[0] + n;
}
