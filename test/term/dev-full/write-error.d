#name: cc, tac and as fail if they cannot write an output, a make rule or a listing
#run: not cc -S -o /dev/full main.c
#run: not cc -S -MD -MF /dev/full main.c
#run: cc --emit-tac main.pept main.c
#run: not tac -o /dev/full main.pept
#run: not as -march pep10 -a=/dev/full -o main.o main.pep

error: cannot write output file '/dev/full'
error: cannot write output file '/dev/full'
error: cannot write output file '/dev/full'
error: cannot write output file '/dev/full'
