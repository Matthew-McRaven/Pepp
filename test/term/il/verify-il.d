#name: il verifies round trips and determinism in each form
#run: il --passes=ssa,gvn,gcm,expand_libcalls,tac --verify-each --verify-roundtrip --verify-determinism -o out.ssa collatz.ssa
# il converts general IL to SSA form before the passes of a level.
#run: il -O1 --verify-each --verify-roundtrip --verify-determinism -o out.ssa collatz.ssa
