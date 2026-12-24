#name: cc -S writes assembly even for a program too large to assemble
#run: cc -O1 -S observability.c
#run: as -march pep10 -o assembled.o observability.s
#run: cc -O1 -c observability.c
# The multiplication in observability.c is a call to compiler-rt, which stays undefined until the program links it.
#run: readelf -s assembled.o
#run: readelf -s observability.o
#run: cc -S too_large.c
#run: not cc -c too_large.c

#...
 +\d+: [0-9a-f]{8} +\d+ \S+ +GLOBAL DEFAULT +UND __mulhi3
#...
 +\d+: [0-9a-f]{8} +\d+ \S+ +GLOBAL DEFAULT +UND __mulhi3
#...
too_large\.c: fatal error: Object code must fit within 65536 bytes\.
