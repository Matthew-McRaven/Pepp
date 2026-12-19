#name: cpp matches slimcc on clang/test/Preprocessor/macro_paste_spacing2.c
#run: cpp -P -o out.i macro_paste_spacing2.c
#cmp: out.i macro_paste_spacing2.expected.i
