#name: addr2line -l reports listing lines
#source: prog.pep
#as: -march pep10 -a=prog.lst
#ld: -T prog.ld
#addr2line: -l 0x103 -e

0103 => 3
