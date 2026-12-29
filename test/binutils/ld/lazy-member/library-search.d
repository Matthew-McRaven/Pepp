#name: ld searches the -L directories for each -l library
#stream: stderr
#run: ar x lib.a
#run: ar rcs libneeded.a needed.o
#run: ld -o out main.o -lneeded -L .
#run: ld -o out main.o -l:lib.a -L .
#run: not ld -o out main.o -lmissing -L .

ld: -lmissing: cannot open file
