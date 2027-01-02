#name: GNU objdump disassembles an executable linked by ld
#run: as -march=rv32i -mabi=ilp32 -o hello.o hello.s
#run: ld -o hello hello.o
#run: objdump -d hello

hello:     file format elf32-littleriscv
Disassembly of section \.text:
00011000 <_start>:
   11000:\s+00100513\s+li\s+a0,1
   11004:\s+000115b7\s+lui\s+a1,0x11
   11008:\s+02c58593\s+addi\s+a1,a1,44 # 1102c <message>
   1100c:\s+00800613\s+li\s+a2,8
   11010:\s+04000893\s+li\s+a7,64
   11014:\s+00000073\s+ecall
   11018:\s+000122b7\s+lui\s+t0,0x12
   1101c:\s+02a2ac23\s+sw\s+a0,56\(t0\) # 12038 <status>
   11020:\s+0382a503\s+lw\s+a0,56\(t0\)
   11024:\s+05e00893\s+li\s+a7,94
   11028:\s+00000073\s+ecall
