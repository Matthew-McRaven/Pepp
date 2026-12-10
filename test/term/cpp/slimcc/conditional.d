#name: cpp matches slimcc on conditional directives
#run: cpp -P -o out.i conditional.c
#cmp: out.i conditional.expected.i
