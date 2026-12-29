#name: tacemu links two files, and rejects mismatched targets
#run: tacemu extra_module.pept --extra-module=extra_module_lib.pept
# module.expected.pept declares rv32.
#run: not tacemu extra_module.pept --extra-module=module.expected.pept

42
module\.expected\.pept: error: targets rv32, but extra_module\.pept targets pep10
