#name: cc accepts GCC's levels, warning names and ignored options, and applies -w and -Werror
#run: cc -O3 -Os -O0 -O -W -Wall -Wno-unknown -g -ggdb3 -pipe -fno-builtin -fdiagnostics-color=auto --print-pipeline-passes warning.c
#run: not cc -c warning.c -fshort-enums
# -w also drops the assembler's warning about a long symbol.
#run: cc -c -Werror -w warning.c quadruple.pep
#run: cc -c -Werror -Wno-error warning.c
#run: not cc -c -Wno-error -Werror warning.c

#...
.*,gvn,.*
#...
-fshort-enums: not supported
warning\.c:17:1: warning: careful
warning\.c:17:1: error: careful
