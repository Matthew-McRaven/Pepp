#name: cpp matches GCC on rescanning and recursive macros
#run: cpp -march rv32 -P -o out.i rescan.c
#cmp: out.i rescan.expected.i
