#name: cc -E preprocesses each C file to stdout and applies -D and -U in order
#run: cc -E -c -P -DFIRST -UFIRST -U SECOND -D SECOND=2 macros.c quadruple.pep macros.c
#run: cc -E -P -std=gnu17 -std=c17 macros.c
#run: not cc -E -o macros.i macros.c quadruple.pep

FIRST 2
FIRST 2
strict
FIRST SECOND
fatal error: cannot specify '-o' with '-c', '-S' or '-E' with multiple files
compilation terminated\.
