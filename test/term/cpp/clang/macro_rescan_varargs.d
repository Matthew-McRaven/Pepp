#name: cpp matches slimcc on clang/test/Preprocessor/macro_rescan_varargs.c
#run: cpp -P -o out.i macro_rescan_varargs.c
#cmp: out.i macro_rescan_varargs.expected.i
