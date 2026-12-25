#name: cpp matches slimcc on clang/test/Preprocessor/skipping_unclean.c
#run: cpp -P -o out.i skipping_unclean.c
#cmp: out.i skipping_unclean.expected.i
