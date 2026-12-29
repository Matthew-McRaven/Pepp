# A CIE in the encoding of DWARF 5 Section 7.24, since as writes no .debug_frame.
.section ".debug_frame", ""
.word 16                # length
.word 0xffffffff        # CIE_id
.byte 4                 # version
.byte 0                 # augmentation
.byte 4                 # address_size
.byte 0                 # segment_selector_size
.ascii "\x01\x7C\x01"   # code_alignment_factor, data_alignment_factor, return_address_register
.ascii "\x0C\x02\x00"   # DW_CFA_def_cfa
.ascii "\x07\x40"       # DW_CFA_undefined
