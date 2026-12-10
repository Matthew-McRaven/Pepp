#name: cpp matches slimcc on clang/test/Preprocessor/hash_space.c
#run: cpp -P -o out.i hash_space.c
#cmp: out.i hash_space.expected.i
