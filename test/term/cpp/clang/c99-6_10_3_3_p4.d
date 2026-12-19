#name: cpp matches slimcc on clang/test/Preprocessor/c99-6_10_3_3_p4.c
#run: cpp -P -o out.i c99-6_10_3_3_p4.c
#cmp: out.i c99-6_10_3_3_p4.expected.i
