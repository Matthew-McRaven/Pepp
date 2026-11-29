#name: addr2line reports linked addresses in an executable
#source: prog.pep
#as: -march pep10
#ld: -T prog.ld
#addr2line: 0x100 0x106 0x0 -e

0100 => 2
0106 => 4
0000 => \?\?
