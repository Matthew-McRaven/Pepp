#name: cpp matches GCC on the limit, type, width and constant macros of integer types
#run: cpp -march rv32 -P -o out.i integer_types.c
#cmp: out.i integer_types.expected.i
