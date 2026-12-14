#name: cpp matches slimcc on rescanning and recursive macros
#run: cpp -P -o out.i rescan.c
#cmp: out.i rescan.expected.i
