#name: readelf -n prints notes
#run: readelf -n notes.o
# notes.o is built by GNU as, since the pepp assembler cannot write SHT_NOTE. See Makefile.

Displaying notes found in: \.note\.pepp
  Owner +Data size \tDescription
  pepp +0x00000004\tNT_VERSION \(version\)
   description data: 01 02 03 04\s*
