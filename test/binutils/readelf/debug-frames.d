#name: readelf --debug-dump=frames prints in GNU's layout
#run: as -march pep10 -o frames.o frames.pep
#run: readelf --debug-dump=frames frames.o
#run: as -march rv32i -o frames-rv32.o frames-rv32.s
#run: readelf --debug-dump=frames frames-rv32.o

Contents of the \.debug_frame section:


00000000 0010 ffffffff CIE
  Version:               4
  Augmentation:          ""
  Pointer Size:          2
  Segment Size:          0
  Code alignment factor: 1
  Data alignment factor: -2
  Return address column: 3

  DW_CFA_def_cfa: r2 \(SP\) ofs 2
  DW_CFA_offset: r3 \(PC\) at cfa-2

00000014 0014 00000000 FDE cie=00000000 pc=0010\.\.0410
  DW_CFA_advance_loc: 3 to 0013
  DW_CFA_def_cfa_offset: 10
  DW_CFA_restore: r1 \(X\)
  DW_CFA_expression: r0 \(A\) \(DW_OP_plus_uconst: 4\)
  DW_CFA_set_loc: 0300

Contents of the \.debug_frame section:


00000000 00000010 ffffffff CIE
  Version:               4
  Augmentation:          ""
  Pointer Size:          4
  Segment Size:          0
  Code alignment factor: 1
  Data alignment factor: -4
  Return address column: 1

  DW_CFA_def_cfa: r2 \(sp\) ofs 0
  DW_CFA_undefined: r64
