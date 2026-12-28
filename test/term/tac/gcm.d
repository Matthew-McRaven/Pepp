#name: tacemu runs QBE's code motion programs before and after ssa, gcm, legalization and the out-of-SSA passes
#run: tacemu gcm.pept
#run: tac --passes=ssa,gcm --verify-each -o gcm.out.pept gcm.pept
#run: tacemu gcm.out.pept
#run: tac --passes=ssa,gcm,expand_libcalls,destruct_ssa,simpljmp,place_blocks --verify-each -o gcm.legal.pept gcm.pept
#run: tacemu gcm.legal.pept

0
0
0
