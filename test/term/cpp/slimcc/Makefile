# Expected output comes from slimcc's -E, so cpp is checked against a reference preprocessor. ../clang holds inputs
# copied from Clang's tests.
SRCS := alloc.c bitint.c codegen.c hashmap.c main.c parse.c preprocess.c strings.c tokenize.c type.c unicode.c
PYTHON ?= python3
# BOOTSTRAP_NO_FENV drops <fenv.h> and the floating-point exception checks in constant folding. _DARWIN_C_SOURCE
# exposes the mkdtemp that main.c calls on macOS.
SLIMCC_CFLAGS := -std=gnu11 -O1 -w -DBOOTSTRAP_NO_FENV -D_DARWIN_C_SOURCE

# Each test passes its own include directories, since -nostdinc drops the system ones.
all:
	test -n "$(SLIMCC)" || { echo "set SLIMCC to a slimcc checkout" >&2; exit 1; }
	build=$$(mktemp -d) && trap 'rm -rf "$${build:?}"' EXIT && \
	$(CC) $(SLIMCC_CFLAGS) -I$(SLIMCC) -o "$$build/slimcc" $(addprefix $(SLIMCC)/,$(SRCS)) platform.c -lm && \
	printf '#!/bin/sh\nexec "%s" -E -nostdinc -std=c17 "$$@"\n' "$$build/slimcc" > "$$build/cpp" && \
	chmod +x "$$build/cpp" && \
	for test in *.d ../clang/*.d; do $(PYTHON) -I ../../../run_dump_test.py --redirect cpp "$$build/cpp" --record $$test || exit 1; done && \
	git -C $(SLIMCC) rev-parse HEAD > slimcc.rev

.PHONY: all
