# Check that GNU readelf reads the common symbols allocated by Pepp without a warning.
# Override PREFIX to select a different binutils
PREFIX ?= riscv64-elf-
PYTHON ?= python3

gnu:
	test -n "$(PEPP_TERM)" || { echo "set PEPP_TERM to a pepp-term executable" >&2; exit 1; }
	$(PYTHON) -I ../../../run_dump_test.py --redirect readelf $(PREFIX)readelf common.d

.PHONY: gnu
