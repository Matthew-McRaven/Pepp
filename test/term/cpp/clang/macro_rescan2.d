#name: cpp matches slimcc on clang/test/Preprocessor/macro_rescan2.c
#run: cpp -P -o out.i macro_rescan2.c
#cmp: out.i macro_rescan2.expected.i
