#name: cc accepts the levels, warning names and ignored options of GCC
#run: cc -O3 -Os -O0 -O -W -Wall -Wno-unknown -g -ggdb3 -pipe -fno-builtin -fdiagnostics-color=auto --print-pipeline-passes warning.c
#run: not cc -c warning.c -fshort-enums

#...
.*,gvn,.*
#...
-fshort-enums: not supported
