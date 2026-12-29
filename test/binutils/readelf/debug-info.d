#name: readelf --debug-dump=info prints in GNU's layout
#run: as -march pep10 -a=prog.lst -o prog.o prog.pep
#run: readelf --debug-dump=info prog.o
# The length of DW_AT_comp_dir varies with the test's directory, so later offsets vary.

Contents of the \.debug_info section:

  Compilation Unit @ offset 0:
   Length:        0x[0-9a-f]+ \(32-bit\)
   Version:       5
   Unit Type:     DW_UT_compile \(1\)
   Abbrev Offset: 0
   Pointer Size:  2
 <0><c>: Abbrev Number: 1 \(DW_TAG_compile_unit\)
    <d>   DW_AT_stmt_list   : 0
#...
    <[0-9a-f]+>   DW_AT_language    : 32769	\(MIPS assembler\)
 <1><[0-9a-f]+>: Abbrev Number: 4 \(DW_TAG_variable\)
    <[0-9a-f]+>   DW_AT_name        : a
#...
 <1><[0-9a-f]+>: Abbrev Number: 0
  Compilation Unit @ offset 0x[0-9a-f]+:
#...
