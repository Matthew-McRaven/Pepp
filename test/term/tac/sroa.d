#name: tacemu runs a program before and after sroa
#run: tacemu sroa.pept
#run: tac --passes=sroa -o sroa.out.pept sroa.pept
#run: tacemu sroa.out.pept
#run: tac --passes=sroa,promote,ssa,gvn,gcm --verify-each -o sroa.opt.pept sroa.pept
#run: tacemu sroa.opt.pept

0
0
0
