#name: ar d deletes the first a.o
#run: ar rcsD lib.a members/a.o
#run: ar qD lib.a members/dup/a.o
#run: ar dD lib.a members/a.o
#cmp: lib.a delete-duplicate.a.expected
