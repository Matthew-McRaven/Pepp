#name: asm links a program against the default OS
#run: asm -s prog.pep --elf prog.elf
#cmp: prog.pepo expected.pepo
# The OS places charOut at 0xFFFE.
#run: readelf -h prog.elf

#...
  Type:\s+EXEC.*
#...
