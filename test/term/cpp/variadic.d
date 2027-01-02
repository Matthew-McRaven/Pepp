#name: cpp matches GCC on variadic macros and __VA_OPT__
#run: cpp -march rv32 -P -o out.i variadic.c
#cmp: out.i variadic.expected.i
