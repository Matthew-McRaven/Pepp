#name: il rejects a -march that disagrees with the file's target
#run: not il -march pep10 module.expected.ssa

error: -march pep10 disagrees with the file's target rv32
