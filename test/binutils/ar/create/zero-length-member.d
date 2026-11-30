#name: a zero-length member
#run: ar rcsD lib.a members/empty.txt members/odd.txt
#cmp: lib.a zero-length-member.a.expected
