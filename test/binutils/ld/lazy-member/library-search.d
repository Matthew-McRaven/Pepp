#name: ld searches the -L directories for each -l library, and reports the -o file it cannot write
#stream: stderr
#run: ar x lib.a
#run: ar rcs libneeded.a needed.o
#run: ld -o out main.o -lneeded -L .
#run: ld -o out main.o -l:lib.a -L .
#run: not ld -o out main.o -lmissing -L .
#run: not ld -o missing/out main.o -lneeded -L .

ld: -lmissing: cannot open file
ld: missing/out: cannot write output file
