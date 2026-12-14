#name: cpp matches slimcc on clang/test/Preprocessor/macro_fn_disable_expand.c
#run: cpp -P -o out.i macro_fn_disable_expand.c
#cmp: out.i macro_fn_disable_expand.expected.i
