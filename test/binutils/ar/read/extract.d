#name: ar x extracts every member
#run: ar rcsD lib.a members/a.o members/odd.txt members/a_member_with_a_long_name.o
#run: ar x lib.a
#cmp: a.o members/a.o
#cmp: odd.txt members/odd.txt
#cmp: a_member_with_a_long_name.o members/a_member_with_a_long_name.o
