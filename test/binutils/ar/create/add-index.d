#name: ar s adds an index
#run: ar rcSD lib.a members/a.o members/odd.txt members/a_member_with_a_long_name.o
#run: ar sD lib.a
#cmp: lib.a add-index.a.expected
