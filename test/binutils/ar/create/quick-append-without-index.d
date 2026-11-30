#name: ar qcS writes no index
#run: ar qcSD lib.a members/a.o members/odd.txt members/a_member_with_a_long_name.o
#cmp: lib.a quick-append-without-index.a.expected
