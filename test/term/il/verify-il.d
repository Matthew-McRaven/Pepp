#name: il verifies round trips and determinism while expanding libcalls
#run: il --passes=ssa,expand_libcalls --verify-round-trip --verify-determinism -o out.ssa collatz.ssa
