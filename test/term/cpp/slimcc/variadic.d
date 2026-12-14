#name: cpp matches slimcc on variadic macros and __VA_OPT__
#run: cpp -P -o out.i variadic.c
#cmp: out.i variadic.expected.i
