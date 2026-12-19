#name: cpp matches slimcc on clang/test/Preprocessor/macro_arg_empty.c
#run: cpp -P -o out.i macro_arg_empty.c
#cmp: out.i macro_arg_empty.expected.i
