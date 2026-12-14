#name: cpp matches slimcc on clang/test/Preprocessor/macro_expand_empty.c
#run: cpp -P -o out.i macro_expand_empty.c
#cmp: out.i macro_expand_empty.expected.i
