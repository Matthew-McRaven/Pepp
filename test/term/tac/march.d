#name: tac rejects a -march that disagrees with the file's target
#run: not tac -march pep10 module.expected.pept

error: -march pep10 disagrees with the file's target rv32
