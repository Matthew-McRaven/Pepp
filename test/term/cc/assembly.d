#name: cc writes Pep/10 assembly that as accepts
#run: cc -O1 -S observability.s observability.c
#run: as -march pep10 -o observability.o observability.s
# The multiplication in observability.c is a call to compiler-rt, which stays undefined until the program links it.
#run: readelf -s observability.o

#...
 +\d+: [0-9a-f]{8} +\d+ \S+ +GLOBAL DEFAULT +UND __mulhi3
#...
