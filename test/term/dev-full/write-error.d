#name: cc and tac fail if they cannot write an output or a make rule
#run: not cc -S -o /dev/full main.c
#run: not cc -S -MD -MF /dev/full main.c
#run: cc --emit-tac main.pept main.c
#run: not tac -o /dev/full main.pept

error: cannot write output file '/dev/full'
error: cannot write output file '/dev/full'
error: cannot write output file '/dev/full'
