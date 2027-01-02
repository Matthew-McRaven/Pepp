#name: ld prints one error when it cannot write the -o file
#run: not ld -o missing/out main.o -l:lib.a -L .

ld: missing/out: cannot write output file
