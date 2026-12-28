#name: tacemu evaluates integer and memory operations before and after legalization
#run: tacemu operations.pept
#run: tac --passes=ssa,strength_reduction,expand_libcalls --verify-each -o operations.legal.pept operations.pept
#run: tacemu operations.legal.pept

0
0
