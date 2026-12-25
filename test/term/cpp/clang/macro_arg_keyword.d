#name: cpp matches slimcc on clang/test/Preprocessor/macro_arg_keyword.c
#run: cpp -P -o out.i macro_arg_keyword.c
#cmp: out.i macro_arg_keyword.expected.i
