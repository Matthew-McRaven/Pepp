#name: ar q appends to an archive
#run: ar rcsD lib.a members/a.o
#run: ar qsD lib.a members/odd.txt members/a_member_with_a_long_name.o
#cmp: lib.a append.a.expected
