#name: ilemu runs a program before and after sroa
#run: ilemu sroa.ssa
#run: il --passes=sroa -o sroa.out.ssa sroa.ssa
#run: ilemu sroa.out.ssa
#run: il --passes=sroa,promote,ssa,gvn,gcm --verify-each -o sroa.opt.ssa sroa.ssa
#run: ilemu sroa.opt.ssa

0
0
0
