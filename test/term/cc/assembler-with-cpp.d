#name: cc assembles the preprocessed text of a .S file
#run: cc -S assembler_with_cpp.S
#run: cc -E -P -U__ASSEMBLER__ assembler_with_cpp.S
# The long label draws a warning, to check that cc reports a line of the .S file.
#run: cc -c -MD -MF - assembler_with_cpp.S

#...
 ASLA
#...
assembled: LDWA 2,i
#...
 RET
; Keep this comment ?'s apostrophe\.
 ASLA
 \.MACRO twice
 ASLA
 ASLA
 \.ENDM
 twice
 RET
assembler_with_cpp\.o: assembler_with_cpp\.S assembler_with_cpp\.h
assembler_with_cpp\.S:22:1: warning: Symbol declaration too long
