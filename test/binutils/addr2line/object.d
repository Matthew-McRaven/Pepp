#name: addr2line reports section offsets in an object
#run: as -march pep10 -o prog.o prog.pep
#run: addr2line -e prog.o 0x0 0x1 0x3 0x6 0x7
# A row covers addresses up to the next row, so 0x1 inside LDWA reports LDWA's line. 0x7 is past RET.

0000 => 2
0001 => 2
0003 => 3
0006 => 4
0007 => \?\?
