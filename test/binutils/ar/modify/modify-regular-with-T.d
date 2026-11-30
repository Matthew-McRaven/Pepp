#name: ar r with T fails on a regular archive and leaves it alone
#run: ar rcsD lib.a members/a.o members/odd.txt members/a_member_with_a_long_name.o
#run: not ar rDT lib.a members/odd.txt
#cmp: lib.a modify-regular-with-T.a.expected

#...
