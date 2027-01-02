// A character constant takes its type from its prefix.
int plain = 'a', utf8 = u8'b', utf16 = u'c', utf32 = U'd', wide = L'e';

// Initializers convert between floating and integer types.
float from_integer = 1, folded = (float)1 + -(float)2, in_parentheses = ((float)1), exact = 1.5f;
int from_sum = 2.5 + 1, from_cast = (int)1.5, from_float = (float)1.5;

// Adjacent literals join under the prefix of any of them, and wide code units take the target's byte order.
#define PRE "x"
unsigned joined = sizeof("a" "b"), from_macro = sizeof(PRE "y\0" "z");
unsigned one_prefix = sizeof("a" L"b" "c"), same_prefix = sizeof(u8"" u8"q");
const char *pointer = "p" "q";
