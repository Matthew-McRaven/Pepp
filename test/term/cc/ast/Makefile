# Regenerate the expected file of each #cmp line from pepp-term, since no other tool prints this tree. Review the diff
# before committing.
PYTHON ?= python3

record:
	test -n "$(PEPP_TERM)" || { echo "set PEPP_TERM to a pepp-term executable" >&2; exit 1; }
	for test in $$(grep -l '^#cmp:' *.d); do \
	  $(PYTHON) -I ../../../run_dump_test.py --record $$test || exit 1; \
	done

.PHONY: record
