#name: cc --emit-ast writes the tree for the target of -march
#run: cc -march rv32 --emit-ast statements.ast statements.c
#cmp: statements.ast statements.expected.ast
