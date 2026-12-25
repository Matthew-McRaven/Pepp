#name: cpp matches slimcc on clang/test/Preprocessor/macro_paste_hashhash.c
#run: cpp -P -o out.i macro_paste_hashhash.c
#cmp: out.i macro_paste_hashhash.expected.i
