#name: ilemu evaluates integer and memory operations before and after legalization
#run: ilemu operations.ssa
#run: il --passes=ssa,strength_reduction,expand_libcalls,expand_wide_integers -o operations.wide.ssa operations.ssa
#run: ilemu operations.wide.ssa

0
