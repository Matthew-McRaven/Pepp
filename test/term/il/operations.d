#name: ilemu evaluates integer and memory operations before and after legalization
#run: ilemu operations.ssa
#run: il --passes=ssa,strength_reduction,expand_libcalls --verify-each -o operations.legal.ssa operations.ssa
#run: ilemu operations.legal.ssa

0
0
