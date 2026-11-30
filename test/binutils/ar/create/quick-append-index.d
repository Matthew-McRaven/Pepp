#name: ar qc writes an index
#run: ar qcD lib.a members/a.o members/odd.txt members/a_member_with_a_long_name.o
#cmp: lib.a quick-append-index.a.expected
