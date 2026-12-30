#name: cpp matches GCC on the macros defined by -march=rv32i
#run: cpp -march=rv32i -mabi=ilp32 -P -o out.i riscv.c
#cmp: out.i riscv.expected.i
