#name: cc links a program against the built-in C library
#run: cc -O1 libc.c
#run: emu --system pep10 --max-steps 100000 a.out --mmo charOut=-
# C89 rejects a repeated typedef, so the headers must share one size_t.
#run: cc -c -std=c89 libc.c

A3yyyy out 7
