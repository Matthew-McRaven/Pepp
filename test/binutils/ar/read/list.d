#name: ar t lists every member
#run: ar rcsD lib.a members/a.o members/odd.txt members/a_member_with_a_long_name.o
#run: ar t lib.a
#cmp: lib.a list.a.expected

a\.o
odd\.txt
a_member_with_a_long_name\.o
