#name: cpp expands macros and includes with -I, -D, and -P
#run: cpp -I inc -D EXTRA=10 -P basic.c

int answer = \(\(32\) \+ \(10\)\);
