#name: cpp matches slimcc on clang/test/Preprocessor/print_line_empty_file.c
#run: cpp -P -o out.i print_line_empty_file.c
#cmp: out.i print_line_empty_file.expected.i
