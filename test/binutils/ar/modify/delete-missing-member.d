#name: ar d reports a missing member, succeeds, and leaves the archive alone
#run: ar rcsD lib.a members/a.o members/odd.txt members/a_member_with_a_long_name.o
#run: ar dD lib.a missing.o
#cmp: lib.a delete-missing-member.a.expected

#...
