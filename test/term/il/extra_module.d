#name: ilemu links two files, and rejects mismatched targets
#run: ilemu extra_module.ssa --extra-module=extra_module_lib.ssa
# module.expected.ssa declares rv32.
#run: not ilemu extra_module.ssa --extra-module=module.expected.ssa

42
module\.expected\.ssa: error: targets rv32, but extra_module\.ssa targets pep10
