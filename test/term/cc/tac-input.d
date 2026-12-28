#name: cc compiles and links the IL written by --emit-tac, and rejects out-of-SSA form
#run: cc -O1 --emit-tac divide.pept divide.c
# -E skips an IL file. -MD has no effect on it.
#run: cc -E divide.pept
#run: cc -O1 -MD divide.pept
#run: emu --system pep10 --max-steps 10000 a.out --mmo charOut=-
# cc converts non-SSA IL to SSA form at -O0, even with --opt-disable=ssa.
#run: cc -c --opt-disable=ssa non_ssa.pept
#run: tac --passes=destruct_ssa -o out_of_ssa.pept divide.pept
#run: not cc -c out_of_ssa.pept

7
out_of_ssa\.pept: error: cannot compile IL in out_of_ssa form
