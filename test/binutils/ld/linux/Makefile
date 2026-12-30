# Check that GNU readelf and objdump read an executable written by Pepp without a warning.
# Override PREFIX to select a different binutils
PREFIX ?= riscv64-elf-
PYTHON ?= python3

gnu:
	test -n "$(PEPP_TERM)" || { echo "set PEPP_TERM to a pepp-term executable" >&2; exit 1; }
	for test in hello.d objdump.gnu; do \
	  $(PYTHON) -I ../../../run_dump_test.py --redirect readelf $(PREFIX)readelf \
	    --redirect objdump $(PREFIX)objdump $$test || exit 1; \
	done

.PHONY: gnu
