#name: cpp matches slimcc on clang/test/Preprocessor/macro_rparen_scan2.c
#run: cpp -P -o out.i macro_rparen_scan2.c
#cmp: out.i macro_rparen_scan2.expected.i
