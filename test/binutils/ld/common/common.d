#name: ld allocates common symbols in .bss
#run: as -march=rv32i -mabi=ilp32 -o common.o common.s
#run: as -march=rv32i -mabi=ilp32 -o other.o other.s
#run: ld -o common common.o other.o
#run: readelf -S -s common

#...
  \[ ?\d+\] \.bss +NOBITS +00012008 001008 000018 00  WA  0   0  8
#...
 +\d+: 00012008     4 OBJECT  LOCAL  DEFAULT +\d+ zeros
#...
 +\d+: 00012010    16 OBJECT  GLOBAL DEFAULT +\d+ buffer
 +\d+: 0001200c     2 OBJECT  GLOBAL DEFAULT +\d+ small
