#name: pepp ld outputs correct section contents
#run: ld -m elf32lriscv -T exec.ld -o out a.o b.o
#run: readelf -x .text -x .data -x .mine -x 1 out
# .mine's second word is _start + 4, after relocation. pepp's ld places .shstrtab at index 1.

Hex dump of section \(\.text\)
  0x00000000 13000000 13055000 13000000\s.*
Hex dump of section \(\.data\)
  0x00000000 44332211 07\s.*
Hex dump of section \(\.mine\)
  0x00000000 88776655 04000100\s.*
Hex dump of section \(\.shstrtab\)
#...
