#name: ar x extracts the first a.o
#run: ar rcsD lib.a members/a.o
#run: ar qD lib.a members/dup/a.o
#run: ar x lib.a a.o
#cmp: a.o members/a.o
