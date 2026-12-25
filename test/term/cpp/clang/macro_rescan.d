#name: cpp matches slimcc on clang/test/Preprocessor/macro_rescan.c
#run: cpp -P -o out.i macro_rescan.c
#cmp: out.i macro_rescan.expected.i
