#name: cpp matches GCC on conditional directives
#run: cpp -march rv32 -P -o out.i conditional.c
#cmp: out.i conditional.expected.i
