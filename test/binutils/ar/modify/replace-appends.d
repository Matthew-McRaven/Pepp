#name: ar r appends new members and updates the index
#run: ar rcsD lib.a members/odd.txt
#run: ar rvD lib.a members/a.o members/a_member_with_a_long_name.o
#cmp: lib.a replace-appends.a.expected

a - members/a\.o
a - members/a_member_with_a_long_name\.o
