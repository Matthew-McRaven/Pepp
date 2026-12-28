#name: cc --emit-ast keeps the tree of a C file when an IL file follows
#run: cc --emit-il statements.ssa statements.c
#run: cc --emit-ast expressions.ast expressions.c statements.ssa
#cmp: expressions.ast expressions.expected.ast
