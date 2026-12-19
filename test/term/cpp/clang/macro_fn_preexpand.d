#name: cpp matches slimcc on clang/test/Preprocessor/macro_fn_preexpand.c
#run: cpp -P -o out.i macro_fn_preexpand.c
#cmp: out.i macro_fn_preexpand.expected.i
