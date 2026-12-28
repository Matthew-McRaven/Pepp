#name: cpp matches GCC on token pasting and stringizing
#run: cpp -march rv32 -P -o out.i paste.c
#cmp: out.i paste.expected.i
