#name: cc writes debug info only under -g
#run: cc -O1 -S -o - divide.c
#run: cc -O1 -S -g -o - --emit-tac - divide.c
# The last level wins, and -gcolumn-info has no level.
#run: cc -O1 -c -g0 -ggdb3 -gcolumn-info divide.c
#run: addr2line -e divide.o 0x0
#run: addr2line -e divide.o --listing divide.s 0x0
#run: readelf --debug-dump=info divide.o
#run: cc -c -gdwarf-5 return_one.pep
#run: addr2line -e return_one.o 0x0
#run: cc -O1 -g -o debug_program divide.c
#run: readelf --debug-dump=info debug_program
#run: readelf --debug-dump=frames debug_program
# The link also loads __divhi3 from compiler-rt.
#run: cc -O1 -g -g0 -o program divide.c
#run: readelf -S program

#...
main:
 +[A-Z].*
#...
 +%0 = load @dividend .*loc = \["divide\.c", 22, 35\].*
#...
 +\.FILE +1 "divide\.c"
 +\.LOC +1 22
#...
0000 => 22
0000 => 5
#...
 +<[0-9a-f]+> +DW_AT_language +: 29	\(C11\)
#...
 <1><[0-9a-f]+>: Abbrev Number: [0-9]+ \(DW_TAG_subprogram\)
 +<[0-9a-f]+> +DW_AT_name +: main
#...
0000 => 17
#...
 <1><[0-9a-f]+>: Abbrev Number: [0-9]+ \(DW_TAG_subprogram\)
 +<[0-9a-f]+> +DW_AT_name +: __divhi3
#...
[0-9a-f]+ [0-9a-f]+ 00000000 FDE cie=00000000 pc=0*[1-9a-f][0-9a-f]*\.\.[0-9a-f]+
#...
 +\[ 3\] \.data .*
 +\[ 4\] \.bss .*
 +\[ 5\] \.strtab .*
#...
