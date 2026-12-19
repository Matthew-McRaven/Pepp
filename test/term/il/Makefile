# Regenerate module.expected.ssa from pepp-term, since no other tool reads this IL. Review the diff before committing.
record:
	test -n "$(PEPP_TERM)" || { echo "set PEPP_TERM to a pepp-term executable" >&2; exit 1; }
	"$(PEPP_TERM)" il -march rv32 -o module.expected.ssa module.ssa

.PHONY: record
