#name: tacemu runs QBE's value numbering and folding programs before and after ssa, gvn, gcm and legalization
#run: tacemu gvn.pept
#run: tac --passes=ssa,gvn,gcm --verify-each -o gvn.out.pept gvn.pept
#run: tacemu gvn.out.pept
#run: tac --passes=ssa,gvn,gcm,expand_libcalls --verify-each -o gvn.legal.pept gvn.pept
#run: tacemu gvn.legal.pept

0
0
0
