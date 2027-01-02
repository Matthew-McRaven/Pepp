# GCC records the expected files of these descriptors. include.d and pragma.d hold their expected output, since GCC
# prints a blank line where a directive or _Pragma yields no token.
TESTS := builtin.d conditional.d integer_types.d paste.d rescan.d riscv.d variadic.d clang/clang.d
export GCC ?= riscv64-elf-gcc
PYTHON ?= python3

record:
	for test in $(TESTS); do \
	  $(PYTHON) -I ../../run_dump_test.py --redirect cpp "$(CURDIR)/gcc-cpp.sh" --record $$test || exit 1; \
	done
	$(GCC) --version | head -1 > gcc.rev

.PHONY: record
