#name: a thin member added by path
#run: ar rcsDT lib.a members/dir/b.o
#run: ar t lib.a
#cmp: lib.a thin-member-by-path.a.expected

members/dir/b\.o
