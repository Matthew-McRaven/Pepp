# Copies Clang's preprocessor tests whose RUN lines use only -E, with no target, flags, or headers. Expected output
# comes from ../slimcc's Makefile, which records these tests as well. Leave out tests that slimcc gets wrong, since
# no expected file may be edited by hand:
#   hash_space.c: slimcc omits the space before a '#' starting a line.
#   macro_fn_comma_swallow.c: slimcc rejects the GNU comma elision in x##,##__VA_ARGS__.
#   macro_paste_empty.c: slimcc expands FOO4 inside its own replacement.
TESTS := builtin_line.c c99-6_10_3_3_p4.c c99-6_10_3_4_p5.c c99-6_10_3_4_p6.c c99-6_10_3_4_p7.c c99-6_10_3_4_p9.c \
	macro_arg_empty.c macro_arg_keyword.c macro_disable.c macro_expand_empty.c \
	macro_fn_disable_expand.c macro_fn_lparen_scan.c macro_fn_lparen_scan2.c macro_fn_placemarker.c \
	macro_fn_preexpand.c macro_fn_varargs_iso.c macro_paste_hard.c macro_paste_hashhash.c \
	macro_paste_none.c macro_paste_simple.c macro_paste_spacing.c macro_paste_spacing2.c macro_rescan.c \
	macro_rescan2.c macro_rescan_varargs.c macro_rparen_scan2.c print_line_empty_file.c skipping_unclean.c

import:
	test -n "$(LLVM)" || { echo "set LLVM to an llvm-project checkout" >&2; exit 1; }
	for f in $(TESTS); do \
	  cp "$(LLVM)/clang/test/Preprocessor/$$f" . && \
	  printf '#name: cpp matches slimcc on clang/test/Preprocessor/%s\n#run: cpp -P -o out.i %s\n#cmp: out.i %s\n' \
	    "$$f" "$$f" "$${f%.c}.expected.i" > "$${f%.c}.d" || exit 1; \
	done
	cp "$(LLVM)/clang/LICENSE.TXT" .
	git -C "$(LLVM)" rev-parse HEAD > llvm.rev

.PHONY: import
