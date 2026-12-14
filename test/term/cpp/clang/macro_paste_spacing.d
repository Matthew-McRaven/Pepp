#name: cpp matches slimcc on clang/test/Preprocessor/macro_paste_spacing.c
#run: cpp -P -o out.i macro_paste_spacing.c
#cmp: out.i macro_paste_spacing.expected.i
