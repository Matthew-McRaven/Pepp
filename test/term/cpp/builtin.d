#name: cpp matches GCC on __COUNTER__, __LINE__, and #line
#run: cpp -march rv32 -P -o out.i builtin.c
#cmp: out.i builtin.expected.i
