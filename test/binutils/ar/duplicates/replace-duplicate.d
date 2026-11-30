#name: ar r replaces the first a.o
#run: ar rcsD lib.a members/a.o
#run: ar qD lib.a members/dup/a.o
#run: ar rD lib.a members/a.o
#cmp: lib.a replace-duplicate.a.expected
