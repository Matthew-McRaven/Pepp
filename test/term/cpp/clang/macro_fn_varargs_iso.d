#name: cpp matches slimcc on clang/test/Preprocessor/macro_fn_varargs_iso.c
#run: cpp -P -o out.i macro_fn_varargs_iso.c
#cmp: out.i macro_fn_varargs_iso.expected.i
