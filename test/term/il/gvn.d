#name: ilemu runs QBE's value numbering and folding programs before and after ssa, gvn, gcm and legalization
#run: ilemu gvn.ssa
#run: il --passes=ssa,gvn,gcm --verify-each -o gvn.out.ssa gvn.ssa
#run: ilemu gvn.out.ssa
#run: il --passes=ssa,gvn,gcm,expand_libcalls --verify-each -o gvn.legal.ssa gvn.ssa
#run: ilemu gvn.legal.ssa

0
0
0
