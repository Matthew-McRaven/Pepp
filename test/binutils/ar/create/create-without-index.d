#name: ar rcS writes no index
#run: ar rcSD lib.a members/a.o members/odd.txt members/a_member_with_a_long_name.o
#cmp: lib.a create-without-index.a.expected
