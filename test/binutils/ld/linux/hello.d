#name: ld links a static Linux executable
#run: as -march=rv32i -mabi=ilp32 -o hello.o hello.s
#run: ld -o hello hello.o
#run: readelf -h -S -l -s hello

#...
  Class:\s+ELF32
  Data:\s+(2's complement, )?little endian
#...
  Type:\s+EXEC.*
  Machine:\s+RISC-V
  Version:\s+0x1
  Entry( point address)?:\s+0x11000
#...
  Flags:\s+0x0
#...
  \[ ?\d+\] \.text +PROGBITS +00011000 001000 00002c 00  AX  0   0  4
  \[ ?\d+\] \.rodata +PROGBITS +0001102c 00102c 000008 00   A  0   0  1
  \[ ?\d+\] \.data +PROGBITS +00012034 001034 000004 00  WA  0   0  1
  \[ ?\d+\] \.bss +NOBITS +00012038 001038 000004 00  WA  0   0  1
#...
  \[ ?\d+\] \.riscv\.attributes +RISCV_ATTRIBUTES? +00000000 [0-9a-f]+ 00001a 00 +0   0  1
#...
  LOAD +0x000000 0x00010000 0x00010000 0x01034 0x01034 R E 0x1000
  LOAD +0x001034 0x00012034 0x00012034 0x00004 0x00008 RW  0x1000
#...
   00     \.text \.rodata\s*
   01     \.data \.bss\s*
#...
 +\d+: 0001102c     8 OBJECT  LOCAL  DEFAULT +\d+ message
 +\d+: 00012038     4 OBJECT  LOCAL  DEFAULT +\d+ status
 +\d+: 00011000     0 FUNC    GLOBAL DEFAULT +\d+ _start
