#name: cc writes debug info only under -g, without changing the assembly
#run: cc -O1 -S -o plain.s divide.c
#run: cc -O1 -S -g -o debug.s --emit-tac - divide.c
#cmp: debug.s plain.s
# The last level wins, and -gcolumn-info has no level.
#run: cc -O1 -c -g0 -ggdb3 -gcolumn-info divide.c
#run: addr2line -e divide.o 0x0
#run: readelf --debug-dump=info divide.o
#run: cc -c -gdwarf-5 return_one.pep
#run: addr2line -e return_one.o 0x0
# The link also loads __divhi3 from compiler-rt.
#run: cc -O1 -g -g0 -o program divide.c
#run: readelf -S program

#...
 +%0 = load @dividend .*loc = \["divide\.c", 22, 35\].*
#...
0000 => 22
#...
 +<[0-9a-f]+> +DW_AT_language +: 29	\(C11\)
#...
 <1><[0-9a-f]+>: Abbrev Number: [0-9]+ \(DW_TAG_subprogram\)
 +<[0-9a-f]+> +DW_AT_name +: main
#...
0000 => 17
#...
 +\[ 3\] \.data .*
 +\[ 4\] \.bss .*
 +\[ 5\] \.strtab .*
#...
