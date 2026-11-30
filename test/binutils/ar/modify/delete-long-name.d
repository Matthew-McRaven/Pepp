#name: ar d removes the long-named member
#run: ar rcsD lib.a members/a.o members/odd.txt members/a_member_with_a_long_name.o
#run: ar dvD lib.a members/a_member_with_a_long_name.o
#cmp: lib.a delete-long-name.a.expected

d - members/a_member_with_a_long_name\.o
