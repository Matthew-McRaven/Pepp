; Defines one symbol and refers to two undefined ones, so the object has symbols and relocations.
a:       .BLOCK  2
         .EXPORT a
         LDWA    i,i
         .WORD   d
         .SECTION ".data","rw"
         .WORD   a
