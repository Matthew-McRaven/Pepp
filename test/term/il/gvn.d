#name: ilemu runs QBE's value numbering and folding programs before and after ssa, gvn, gcm and legalization
#run: ilemu gvn.ssa
#run: il --passes=ssa,gvn,gcm -o gvn.out.ssa gvn.ssa
#run: ilemu gvn.out.ssa
#run: il --passes=ssa,gvn,gcm,expand_libcalls,expand_wide_integers -o gvn.wide.ssa gvn.ssa
#run: ilemu gvn.wide.ssa

0
