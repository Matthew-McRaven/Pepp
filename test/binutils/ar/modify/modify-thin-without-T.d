#name: ar r without T fails on a thin archive and leaves it alone
#run: ar rcsDT lib.a members/a.o members/odd.txt members/a_member_with_a_long_name.o
#run: not ar rD lib.a members/odd.txt
#cmp: lib.a modify-thin-without-T.a.expected

#...
