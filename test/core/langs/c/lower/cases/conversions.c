extern int *p, *q;

// Each parameter has a slot. Plain char is signed on pep10 and unsigned on rv32.
int f(int a, char c) { int x; int y = a + c; return (x) + y; }

// Neither converting a _Bool to unsigned char nor promoting a sub-word value to int needs an extension.
signed char n(void) { return (signed char)300 + (unsigned char)-1 + (unsigned char)(_Bool)2; }

// Only pep10 has a long wider than int and pointers, so only it extends: a pointer by zeros, and p - q by sign.
int t(void) { return (long)-1 + 70000L; }
long l(void) { return (long)p; }
long d(void) { return p - q; }

// long long is i64, and shl takes its amount in the class of int, so a long long amount narrows first.
long long h(void) { return 1LL << (2LL + 1LL); }
