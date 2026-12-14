#name: cpp matches slimcc on clang/test/Preprocessor/macro_fn_placemarker.c
#run: cpp -P -o out.i macro_fn_placemarker.c
#cmp: out.i macro_fn_placemarker.expected.i
