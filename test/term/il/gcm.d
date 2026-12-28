#name: ilemu runs QBE's code motion programs before and after ssa, gcm and legalization
#run: ilemu gcm.ssa
#run: il --passes=ssa,gcm --verify-each -o gcm.out.ssa gcm.ssa
#run: ilemu gcm.out.ssa
#run: il --passes=ssa,gcm,expand_libcalls --verify-each -o gcm.legal.ssa gcm.ssa
#run: ilemu gcm.legal.ssa

0
0
0
