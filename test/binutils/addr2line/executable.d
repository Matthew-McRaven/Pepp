#name: addr2line reports linked addresses in an executable
#run: as -march pep10 -o prog.o prog.pep
#run: ld -T prog.ld -o prog prog.o
#run: addr2line -e prog 0x100 0x106 0x0

0100 => 2
0106 => 4
0000 => \?\?
