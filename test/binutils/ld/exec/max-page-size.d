#name: ld aligns segments to -z max-page-size
#run: ld -m elf32lriscv -T exec.ld -z max-page-size=0x4000 -o out a.o b.o
#run: readelf -l out

#...
  LOAD +0x004000 0x00010000 .* R E 0x4000
  LOAD +0x008000 0x00020000 .* RW  0x4000
#...
