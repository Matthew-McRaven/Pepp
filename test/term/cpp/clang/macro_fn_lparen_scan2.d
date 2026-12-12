#name: cpp matches slimcc on clang/test/Preprocessor/macro_fn_lparen_scan2.c
#run: cpp -P -o out.i macro_fn_lparen_scan2.c
#cmp: out.i macro_fn_lparen_scan2.expected.i
