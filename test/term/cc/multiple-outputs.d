#name: cc rejects -o for several objects
#run: not cc -c -o divide.o divide.c quadruple.pep

error: cannot specify '-o' with '-c', '-S' or '-E' with multiple files
