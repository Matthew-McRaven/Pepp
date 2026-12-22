#name: il verifies round trips and determinism while expanding wide integers
#run: il --passes=ssa,expand_libcalls,expand_wide_integers --verify-round-trip --verify-determinism -o out.ssa collatz.ssa
