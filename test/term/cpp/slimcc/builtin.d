#name: cpp matches slimcc on __COUNTER__, __LINE__, and #line
#run: cpp -P -o out.i builtin.c
#cmp: out.i builtin.expected.i
