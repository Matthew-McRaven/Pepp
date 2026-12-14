#name: cpp matches slimcc on clang/test/Preprocessor/macro_paste_none.c
#run: cpp -P -o out.i macro_paste_none.c
#cmp: out.i macro_paste_none.expected.i
