#name: ar rc without s still writes an index
#run: ar rcD lib.a members/a.o members/odd.txt members/a_member_with_a_long_name.o
#cmp: lib.a create-without-index-flag.a.expected
