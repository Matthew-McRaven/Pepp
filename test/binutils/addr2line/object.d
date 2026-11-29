#name: addr2line reports section offsets in an object
#source: prog.pep
#as: -march pep10
#addr2line: 0x0 0x1 0x3 0x6 0x7 -e
# A row covers addresses up to the next row, so 0x1 inside LDWA reports LDWA's line. 0x7 is past RET.

0000 => 2
0001 => 2
0003 => 3
0006 => 4
0007 => \?\?
