#name: exit and abort end a program from a nested call
#run: cc "-DEND=exit(0)" exit.c
#run: emu --system pep10 --max-steps 10000 a.out --mmo charOut=-
#run: cc "-DEND=exit(7)" exit.c
#run: emu --system pep10 --max-steps 10000 a.out --mmo charOut=-
#run: cc "-DEND=abort()" exit.c
#run: emu --system pep10 --max-steps 10000 a.out --mmo charOut=-

Main failed with return value 7
Main failed with return value 134
