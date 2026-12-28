#name: tac verifies round trips and determinism in each form
#run: tac --passes=ssa,gvn,gcm,expand_libcalls,destruct_ssa --verify-each --verify-roundtrip --verify-determinism -o out.pept collatz.pept
# tac converts non-SSA IL to SSA form before the passes of a level.
#run: tac -O1 --verify-each --verify-roundtrip --verify-determinism -o out.pept collatz.pept
