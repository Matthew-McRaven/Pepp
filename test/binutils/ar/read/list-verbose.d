#name: ar tv lists members verbosely
#run: ar rcsD lib.a members/a.o members/odd.txt members/a_member_with_a_long_name.o
#run: ar tv lib.a
# The date is the zero timestamp in local time.

rw-r--r-- 0/0    752 .* a\.o
rw-r--r-- 0/0      3 .* odd\.txt
rw-r--r-- 0/0    624 .* a_member_with_a_long_name\.o
