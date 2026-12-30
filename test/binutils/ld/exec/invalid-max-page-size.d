#name: ld ignores an unknown -z keyword and rejects an invalid page size
#run: not ld -T exec.ld -z foo -z max-page-size=3 -o out a.o b.o

ld: warning: -z foo ignored
-z: invalid maximum page size `3'
