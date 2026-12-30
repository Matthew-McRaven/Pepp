// p is a's address plus one element, padding precedes s.i, and t is zeroed.
int a[] = {1, 2}; int *p = a + 1; struct { char c; int i; } s = {1, 2}; int t;
static const int k = 3; union { int i; char c; } u = {7};

// The embedded zero stays, and str shares the string object of greet.
const char *greet(void) { return "hi\0yo"; }
char *str = "hi\0yo";

// A char16_t unit takes two bytes in the target's byte order.
const unsigned short *wide(void) { return u"ab"; }

// Objects of thread and static storage duration keep their extended alignments.
thread_local _Alignas(64) char over = 5; int *literal = &(_Alignas(4096) int){6};

// An array is constant if its elements are const.
const char rows[2][1] = {{1}, {2}}; const char *element = (const char[]){4};

// An alignment specifier on any declaration aligns the definition.
_Alignas(8) extern int before; int before = 8; int after = 9; _Alignas(8) extern int after;
int none; _Alignas(8) extern int none;

// A structure constant, named or a compound literal, initializes an object or an element.
struct pair {
  int a, b;
};
constexpr struct pair one = {1, 2};
static struct pair copy = one;
struct pair pairs[] = {one, (constexpr struct pair){3}};

// Only a null pointer converts to false.
bool flags[] = {nullptr, &a[1], greet, (int *)0, (int *)8};
