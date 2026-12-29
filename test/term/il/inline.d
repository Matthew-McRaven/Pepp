#name: ilemu runs a program before and after inline
#run: ilemu inline.ssa
#run: il --passes=inline -o inline.out.ssa inline.ssa
#run: ilemu inline.out.ssa
#run: il --passes=inline,promote,ssa,gvn,gcm,lowerswitch --verify-each -o inline.opt.ssa inline.ssa
#run: ilemu inline.opt.ssa

0
0
0
