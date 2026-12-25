#name: cc applies -w, -Werror and -Wno-error
# -w also drops the assembler's warning about a long symbol.
#run: cc -c -Werror -w warning.c quadruple.pep
#run: cc -c -Werror -Wno-error warning.c
#run: not cc -c -Wno-error -Werror warning.c

warning\.c:17:1: warning: careful
warning\.c:17:1: error: careful
