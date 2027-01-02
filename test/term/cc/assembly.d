#name: cc -S writes assembly even for a program too large to assemble
#run: cc -O1 -S divide.c
#run: as -march pep10 -o assembled.o divide.s
#run: cc -O1 -c divide.c
# divide.c divides by calling __divhi3 from compiler-rt, so the symbol stays undefined until link time.
#run: readelf -s assembled.o
#run: readelf -s divide.o
#run: cc -S too_large.c
#run: not cc -c too_large.c

#...
 +\d+: [0-9a-f]{8} +\d+ \S+ +GLOBAL DEFAULT +UND __divhi3
#...
 +\d+: [0-9a-f]{8} +[1-9]\d* FUNC +GLOBAL DEFAULT +\d+ main
#...
 +\d+: [0-9a-f]{8} +\d+ \S+ +GLOBAL DEFAULT +UND __divhi3
#...
 +\d+: [0-9a-f]{8} +[1-9]\d* FUNC +GLOBAL DEFAULT +\d+ main
#...
too_large\.c: fatal error: object code must fit within 65536 bytes\.
