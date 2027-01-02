#name: tacemu runs a program before and after tail_recursion_elimination
#run: tacemu tail_recursion.pept
#run: tac --passes=ssa,tail_recursion_elimination --verify-each -o tail_recursion.out.pept tail_recursion.pept
#run: tacemu tail_recursion.out.pept
#run: tac --passes=loadopt,gvn,simplcfg,gcm --verify-each -o tail_recursion.opt.pept tail_recursion.out.pept
#run: tacemu tail_recursion.opt.pept

0
0
0
