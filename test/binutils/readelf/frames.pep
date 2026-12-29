; A CIE and an FDE in the encoding of DWARF 5 Section 7.24, since as writes no .debug_frame.
         .SECTION ".debug_frame", ""
         .WORD   0               ;length
         .WORD   16
         .WORD   0xFFFF          ;CIE_id
         .WORD   0xFFFF
         .BYTE   4               ;version
         .BYTE   0               ;augmentation
         .BYTE   2               ;address_size
         .BYTE   0               ;segment_selector_size
         .ASCII  "\x01\x7E\x03"  ;code_alignment_factor, data_alignment_factor, return_address_register
         .ASCII  "\x0C\x02\x02"  ;DW_CFA_def_cfa
         .ASCII  "\x83\x01"      ;DW_CFA_offset

         .WORD   0               ;length
         .WORD   20
         .WORD   0               ;CIE_pointer
         .WORD   0
         .WORD   0x0010          ;initial_location
         .WORD   0x0400          ;address_range
         .ASCII  "\x43"          ;DW_CFA_advance_loc
         .ASCII  "\x0E\x0A"      ;DW_CFA_def_cfa_offset
         .ASCII  "\xC1"          ;DW_CFA_restore
         .ASCII  "\x10\x00\x02\x23\x04" ;DW_CFA_expression, DW_OP_plus_uconst 4
         .ASCII  "\x01\x03\x00"  ;DW_CFA_set_loc
