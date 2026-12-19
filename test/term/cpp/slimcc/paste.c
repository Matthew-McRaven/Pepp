#define CAT(a, b) a##b
#define XCAT(a, b) CAT(a, b)
#define STR(x) #x
#define XSTR(x) STR(x)
#define HASH_HASH # ## #
#define WIDE(x) L## #x
#define T3(x, y, z) x##y##z
CAT(x, 1) CAT(, y) CAT(z, ) CAT(,) CAT(<, <=) CAT(1, e) CAT(-, >)
XCAT(CAT(a, b), c) CAT(a, XCAT(b, c))
XSTR(CAT(a, b)) STR( a  +   b ) STR("q\n" '\'' \n) STR()
XSTR(HASH_HASH) WIDE(text)
T3(1, 2, 3) T3(, 4, 5) T3(6, , 7) T3(8, 9, ) T3(10, , ) T3(, 11, ) T3(, , 12) T3(, , )
