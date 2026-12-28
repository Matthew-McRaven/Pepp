#name: ilemu runs a program before and after tail_recursion_elimination
#run: ilemu tail_recursion.ssa
#run: il --passes=ssa,tail_recursion_elimination --verify-each -o tail_recursion.out.ssa tail_recursion.ssa
#run: ilemu tail_recursion.out.ssa
#run: il --passes=loadopt,gvn,simplcfg,gcm --verify-each -o tail_recursion.opt.ssa tail_recursion.out.ssa
#run: ilemu tail_recursion.opt.ssa

0
0
0
