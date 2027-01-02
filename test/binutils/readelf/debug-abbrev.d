#name: readelf --debug-dump=abbrev prints in GNU's layout
#run: as -march pep10 -o prog.o prog.pep
#run: readelf --debug-dump=abbrev prog.o

Contents of the \.debug_abbrev section:

  Number TAG \(0\)
   1      DW_TAG_compile_unit    \[has children\]
    DW_AT_stmt_list    DW_FORM_sec_offset
#...
    DW_AT_language     DW_FORM_data2
    DW_AT value: 0     DW_FORM value: 0
#...
   3      DW_TAG_variable    \[no children\]
#...
