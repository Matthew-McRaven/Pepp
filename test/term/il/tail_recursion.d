#name: ilemu runs a program before and after tail_recursion_elimination
#run: ilemu tail_recursion.ssa
#run: il --passes=ssa,tail_recursion_elimination -o tail_recursion.out.ssa tail_recursion.ssa
#run: ilemu tail_recursion.out.ssa
#run: il --passes=ssa,tail_recursion_elimination,loadopt,gvn,simplcfg,gcm -o tail_recursion.opt.ssa tail_recursion.ssa
#run: ilemu tail_recursion.opt.ssa

0
0
0
