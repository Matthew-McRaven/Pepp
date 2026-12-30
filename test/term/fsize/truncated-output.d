#name: cc deletes a truncated output
#fsize: 0
#run: not cc -S -o main.s main.c
#run: not cc -c main.s

error: cannot write output file 'main.s'
error: cannot open source file 'main.s'
