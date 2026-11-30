#name: a member added by path
#run: ar rcsD lib.a members/dir/b.o
#run: ar t lib.a
#cmp: lib.a member-by-path.a.expected

b\.o
