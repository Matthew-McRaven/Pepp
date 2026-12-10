#name: cpp matches slimcc on clang/test/Preprocessor/macro_paste_hard.c
#run: cpp -P -o out.i macro_paste_hard.c
#cmp: out.i macro_paste_hard.expected.i
