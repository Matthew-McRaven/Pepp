#name: addr2line -l reports listing lines
#run: as -march pep10 -a=prog.lst -o prog.o prog.pep
#run: ld -T prog.ld -o prog prog.o
#run: addr2line -l prog.lst -e prog 0x103

0103 => 3
