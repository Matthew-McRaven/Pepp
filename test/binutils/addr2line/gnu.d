#name: addr2line falls back to searching line ables
#run: addr2line -e gnu.elf 0x100 0x104 0x108 0x10c

0100 => 4
0104 => 5
0108 => 6
010c => \?\?
