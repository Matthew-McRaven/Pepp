#name: cpp matches GCC on Clang's preprocessor tests
#run: cpp -march rv32 -P -o c99-6_10_3_3_p4.i c99-6_10_3_3_p4.c
#cmp: c99-6_10_3_3_p4.i c99-6_10_3_3_p4.expected.i
#run: cpp -march rv32 -P -o c99-6_10_3_4_p7.i c99-6_10_3_4_p7.c
#cmp: c99-6_10_3_4_p7.i c99-6_10_3_4_p7.expected.i
#run: cpp -march rv32 -P -o c99-6_10_3_4_p9.i c99-6_10_3_4_p9.c
#cmp: c99-6_10_3_4_p9.i c99-6_10_3_4_p9.expected.i
#run: cpp -march rv32 -P -o hash_space.i hash_space.c
#cmp: hash_space.i hash_space.expected.i
#run: cpp -march rv32 -P -o macro_arg_empty.i macro_arg_empty.c
#cmp: macro_arg_empty.i macro_arg_empty.expected.i
#run: cpp -march rv32 -P -o macro_arg_keyword.i macro_arg_keyword.c
#cmp: macro_arg_keyword.i macro_arg_keyword.expected.i
#run: cpp -march rv32 -P -o macro_disable.i macro_disable.c
#cmp: macro_disable.i macro_disable.expected.i
#run: cpp -march rv32 -P -o macro_fn_disable_expand.i macro_fn_disable_expand.c
#cmp: macro_fn_disable_expand.i macro_fn_disable_expand.expected.i
#run: cpp -march rv32 -P -o macro_fn_lparen_scan.i macro_fn_lparen_scan.c
#cmp: macro_fn_lparen_scan.i macro_fn_lparen_scan.expected.i
#run: cpp -march rv32 -P -o macro_fn_placemarker.i macro_fn_placemarker.c
#cmp: macro_fn_placemarker.i macro_fn_placemarker.expected.i
#run: cpp -march rv32 -P -o macro_fn_preexpand.i macro_fn_preexpand.c
#cmp: macro_fn_preexpand.i macro_fn_preexpand.expected.i
#run: cpp -march rv32 -P -o macro_fn_varargs_iso.i macro_fn_varargs_iso.c
#cmp: macro_fn_varargs_iso.i macro_fn_varargs_iso.expected.i
#run: cpp -march rv32 -P -o macro_paste_empty.i macro_paste_empty.c
#cmp: macro_paste_empty.i macro_paste_empty.expected.i
#run: cpp -march rv32 -P -o macro_paste_hard.i macro_paste_hard.c
#cmp: macro_paste_hard.i macro_paste_hard.expected.i
#run: cpp -march rv32 -P -o macro_paste_hashhash.i macro_paste_hashhash.c
#cmp: macro_paste_hashhash.i macro_paste_hashhash.expected.i
#run: cpp -march rv32 -P -o macro_paste_none.i macro_paste_none.c
#cmp: macro_paste_none.i macro_paste_none.expected.i
#run: cpp -march rv32 -P -o macro_paste_simple.i macro_paste_simple.c
#cmp: macro_paste_simple.i macro_paste_simple.expected.i
#run: cpp -march rv32 -P -o macro_paste_spacing.i macro_paste_spacing.c
#cmp: macro_paste_spacing.i macro_paste_spacing.expected.i
#run: cpp -march rv32 -P -o macro_paste_spacing2.i macro_paste_spacing2.c
#cmp: macro_paste_spacing2.i macro_paste_spacing2.expected.i
#run: cpp -march rv32 -P -o macro_rescan2.i macro_rescan2.c
#cmp: macro_rescan2.i macro_rescan2.expected.i
#run: cpp -march rv32 -P -o macro_rescan_varargs.i macro_rescan_varargs.c
#cmp: macro_rescan_varargs.i macro_rescan_varargs.expected.i
#run: cpp -march rv32 -P -o macro_rparen_scan2.i macro_rparen_scan2.c
#cmp: macro_rparen_scan2.i macro_rparen_scan2.expected.i
#run: cpp -march rv32 -P -o print_line_empty_file.i print_line_empty_file.c
#cmp: print_line_empty_file.i print_line_empty_file.expected.i
#run: cpp -march rv32 -P -o skipping_unclean.i skipping_unclean.c
#cmp: skipping_unclean.i skipping_unclean.expected.i
