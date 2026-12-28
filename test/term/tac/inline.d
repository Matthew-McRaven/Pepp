#name: tacemu runs a program before and after inline
#run: tacemu inline.pept
#run: tac --passes=inline -o inline.out.pept inline.pept
#run: tacemu inline.out.pept
#run: tac --passes=inline,promote,ssa,gvn,gcm,lowerswitch --verify-each -o inline.opt.pept inline.pept
#run: tacemu inline.opt.pept

0
0
0
