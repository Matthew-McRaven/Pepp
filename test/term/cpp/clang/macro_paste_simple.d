#name: cpp matches slimcc on clang/test/Preprocessor/macro_paste_simple.c
#run: cpp -P -o out.i macro_paste_simple.c
#cmp: out.i macro_paste_simple.expected.i
