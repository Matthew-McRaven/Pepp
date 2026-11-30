#name: readelf -x fails on a section that does not exist
#run: not readelf -x .missing notes.o

Section '\.missing' was not dumped because it does not exist
