# Copies Clang's preprocessor tests whose RUN lines use only -E, with no target, flags, or headers. ../Makefile records
# their expected output from GCC. Leave out each test that Pepp rejects or prints unlike GCC:
#   builtin_line.c and c99-6_10_3_4_p5.c: GCC indents a line up to the column of its first token.
#   macro_expand_empty.c: GCC prints a line for an expansion that yields no token.
#   macro_fn_lparen_scan2.c and macro_rescan.c: GCC separates a number from a sign that follows an expansion.
#   c99-6_10_3_4_p6.c: GCC splices a line at a backslash followed by a space.
#   macro_fn_comma_swallow.c: Pepp rejects x##,##__VA_ARGS__, which pastes x to a comma.
TESTS := c99-6_10_3_3_p4.c c99-6_10_3_4_p7.c c99-6_10_3_4_p9.c hash_space.c macro_arg_empty.c macro_arg_keyword.c \
	macro_disable.c macro_fn_disable_expand.c macro_fn_lparen_scan.c macro_fn_placemarker.c macro_fn_preexpand.c \
	macro_fn_varargs_iso.c macro_paste_empty.c macro_paste_hard.c macro_paste_hashhash.c macro_paste_none.c \
	macro_paste_simple.c macro_paste_spacing.c macro_paste_spacing2.c macro_rescan2.c macro_rescan_varargs.c \
	macro_rparen_scan2.c print_line_empty_file.c skipping_unclean.c

import:
	test -n "$(LLVM)" || { echo "set LLVM to an llvm-project checkout" >&2; exit 1; }
	for f in $(TESTS); do cp "$(LLVM)/clang/test/Preprocessor/$$f" . || exit 1; done
	{ echo "#name: cpp matches GCC on Clang's preprocessor tests"; \
	  for f in $(basename $(TESTS)); do \
	    printf '#run: cpp -march rv32 -P -o %s.i %s.c\n#cmp: %s.i %s.expected.i\n' $$f $$f $$f $$f; \
	  done; } > clang.d
	cp "$(LLVM)/clang/LICENSE.TXT" .
	git -C "$(LLVM)" rev-parse HEAD > llvm.rev

.PHONY: import
