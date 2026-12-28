#name: exit, abort and a failed assert end a program from a nested call
#run: cc "-DEND=exit(0)" exit.c
#run: emu --system pep10 --max-steps 10000 a.out --mmo charOut=-
#run: cc "-DEND=exit(7)" exit.c
#run: emu --system pep10 --max-steps 10000 a.out --mmo charOut=-
#run: cc "-DEND=abort()" exit.c
#run: emu --system pep10 --max-steps 10000 a.out --mmo charOut=-
#run: cc -include assert.h "-DEND=assert(depth > 0)" exit.c
#run: emu --system pep10 --max-steps 100000 a.out --mmo charOut=-
#run: cc -DNDEBUG -include assert.h "-DEND={ assert(depth > 0); return 4; }" exit.c
#run: emu --system pep10 --max-steps 10000 a.out --mmo charOut=-

Main failed with return value 7
Main failed with return value 134
Assertion failed: depth > 0, function nested, file exit\.c, line 20\.
Main failed with return value 134
Main failed with return value 7
