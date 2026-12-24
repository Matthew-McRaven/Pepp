#name: cc links C, assembly and archive files
#run: cc -O1 -c divide.c observability.c
#run: ar rcs libscale.a divide.o observability.o
# divide.o also defines main, so the test fails if the linker loads every member of the archive.
#run: cc -O1 -o mixed.elf mixed.c quadruple.pep libscale.a
#run: readelf -s mixed.elf

#...
 +\d+: [0-9a-f]{8} +\d+ FUNC +GLOBAL DEFAULT +\d+ main
 +\d+: [0-9a-f]{8} +\d+ FUNC +GLOBAL DEFAULT +\d+ quadruple
 +\d+: [0-9a-f]{8} +\d+ FUNC +GLOBAL DEFAULT +\d+ scale
#...
