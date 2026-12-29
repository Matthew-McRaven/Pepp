#name: cc assembles the preprocessed text of a .S file
#run: cc -S assembler_with_cpp.S
#run: cc -E -P -U__ASSEMBLER__ assembler_with_cpp.S
# The long labels draw warnings, to check line numbers before a macro and after a #line in its body.
#run: cc -c -g -MD -MF - assembler_with_cpp.S
#run: readelf --wl assembler_with_cpp.o

#...
 ASLA
#...
assembled: LDWA 2,i
#...
afterwards: RET
; Keep this comment ?'s apostrophe\.
 ASLA
 \.MACRO twice
 ASLA
 ASLA
 \.ENDM
 twice
afterwards: RET
assembler_with_cpp\.o: assembler_with_cpp\.S assembler_with_cpp\.h
assembler_with_cpp\.S:22:1: warning: symbol declaration too long
assembler_with_cpp\.S:43:1: warning: symbol declaration too long
#...
assembler_with_cpp\.h +18 +\S+ +x +\.text
#...
assembler_with_cpp\.S +43 +\S+ +x +\.text
assembler_with_cpp\.S +- +\S+ +\.text
