#name: cpp matches slimcc on token pasting and stringizing
#run: cpp -P -o out.i paste.c
#cmp: out.i paste.expected.i
