// Specifiers in any order apply to every declarator.
static const unsigned long a, b;
long int const static unsigned c;
extern volatile long double d;
char(e);
signed char((f));
typedef const unsigned long Fixed;
typedef const unsigned long Fixed;
volatile Fixed g;

// 'typeof' keeps qualifiers and array types, and 'typeof_unqual' strips element but not pointee qualifiers.
const int cx = 1;
int arr[3];
const char *const names[2];
typeof(cx) kept;
typeof_unqual(cx) stripped;
typeof(int *) from_type_name;
typeof(arr) array;
typeof_unqual(names) pointers;
typeof(cx) const volatile added;
__typeof__(1 + 2L) from_sum;

// An inferred type takes the declaration's qualifiers, not the initializer's, and ignores braces (C23 6.7.9p2).
int one(void);
auto i1 = 3.5;
static auto i2 = 1;
const auto i3 = 'x';
auto i4 = "hi";
auto i5 = one;
constexpr auto i6 = 2;
restrict auto i7 = &i2;
extern auto i8 = 1;
auto(i9) = 1;
auto braces = {1};
auto trailing_comma = {
    2,
};
auto string_in_braces = {"ab"};
double dx;
void locals(void) {
  auto dx = 1;
  auto n = nullptr;
  typeof(dx) hides_double;
  auto unqualified = i3;
  thread_local static auto t = 1;
  register auto r = 1;
}

_BitInt(3) ba, *bb;
unsigned _BitInt(sizeof(long) * 8) bc;
const _BitInt(5) signed bd;
_BitInt(2) unsigned be;
typedef _BitInt(7) Word;
Word bf;
_BitInt(64) bi;
unsigned nine_bits = sizeof(_BitInt(9));
