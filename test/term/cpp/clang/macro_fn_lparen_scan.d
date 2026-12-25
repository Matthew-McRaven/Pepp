#name: cpp matches slimcc on clang/test/Preprocessor/macro_fn_lparen_scan.c
#run: cpp -P -o out.i macro_fn_lparen_scan.c
#cmp: out.i macro_fn_lparen_scan.expected.i
