#name: cpp matches slimcc on clang/test/Preprocessor/macro_disable.c
#run: cpp -P -o out.i macro_disable.c
#cmp: out.i macro_disable.expected.i
