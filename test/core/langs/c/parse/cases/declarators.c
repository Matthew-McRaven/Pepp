int *array_of_pointers[3], (*pointer_to_array)[3], grid[2][3], *pointer, object, open[];
void *volatile *pointer_to_volatile;
// The qualifiers of an array type also apply to its elements (C23 6.7.3p10).
typedef int *Row[2];
const restrict Row row;

int fn(void), *empty_list(), (*operations[2])(void);
typedef int F(void);
F from_typedef;
int (*binary)(int, int);

// Array and function parameters adjust to pointers, and the function's type drops qualifiers (C23 6.7.6.3p6, p7).
int adjusted(int a[4], void g(void), register const char *s);
int qualified(int a[static 2], int b[const], int c[const restrict 3][4]);

// A typedef name in parentheses starts a parameter list (C23 6.7.6.3p10).
typedef const unsigned long Fixed;
int variadic(int(Fixed), int (*)[3], int[], ...);
