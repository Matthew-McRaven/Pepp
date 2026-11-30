#name: ar t lists both members called a.o
#run: ar rcsD lib.a members/a.o
#run: ar qD lib.a members/dup/a.o
#run: ar t lib.a
#cmp: lib.a list-duplicates.a.expected

a\.o
a\.o
