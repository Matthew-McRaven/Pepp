#name: cc -c writes the same object as cc -S followed by as
#run: cc -O1 -S observability.c
#run: as -march pep10 -o assembled.o observability.s
#run: cc -O1 -c observability.c
#cmp: observability.o assembled.o
# The multiplication in observability.c is a call to compiler-rt, which stays undefined until the program links it.
#run: readelf -s observability.o

#...
 +\d+: [0-9a-f]{8} +\d+ \S+ +GLOBAL DEFAULT +UND __mulhi3
#...
