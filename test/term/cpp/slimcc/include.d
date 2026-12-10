#name: cpp matches slimcc on includes and __has_include
#run: cpp -I inc -isystem sys1 -isystem sys2 -P -o out.i include.c
#cmp: out.i include.expected.i
