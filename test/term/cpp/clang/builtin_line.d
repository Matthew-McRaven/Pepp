#name: cpp matches slimcc on clang/test/Preprocessor/builtin_line.c
#run: cpp -P -o out.i builtin_line.c
#cmp: out.i builtin_line.expected.i
