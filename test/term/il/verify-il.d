#name: il verifies round trips and determinism in each form
#run: il --passes=ssa,gvn,gcm,expand_libcalls,tac --verify-round-trip --verify-determinism -o out.ssa collatz.ssa
