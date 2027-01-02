#name: cc --emit-ast keeps the tree of a C file when an IL file follows
#run: cc --emit-tac statements.pept statements.c
#run: cc --emit-ast expressions.ast expressions.c statements.pept
#cmp: expressions.ast expressions.expected.ast
