#name: cc --emit-ast writes the tree of a C file
#run: cc --emit-ast expressions.ast expressions.c
#cmp: expressions.ast expressions.expected.ast
