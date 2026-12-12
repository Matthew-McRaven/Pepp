#name: cpp matches slimcc on clang/test/Preprocessor/c99-6_10_3_4_p7.c
#run: cpp -P -o out.i c99-6_10_3_4_p7.c
#cmp: out.i c99-6_10_3_4_p7.expected.i
