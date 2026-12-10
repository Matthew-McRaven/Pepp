#name: cpp matches slimcc on pragmas
#run: cpp -P -o out.i pragma.c
#cmp: out.i pragma.expected.i
