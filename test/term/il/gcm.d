#name: ilemu runs QBE's code motion programs before and after ssa, gcm and legalization
#run: ilemu gcm.ssa
#run: il --passes=ssa,gcm -o gcm.out.ssa gcm.ssa
#run: ilemu gcm.out.ssa
#run: il --passes=ssa,gcm,expand_libcalls,expand_wide_integers -o gcm.wide.ssa gcm.ssa
#run: ilemu gcm.wide.ssa

0
