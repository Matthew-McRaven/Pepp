#name: cc compiles and links the IL written by --emit-il, and rejects TAC
#run: cc -O1 --emit-il divide.ssa divide.c
# -E skips an IL file. -MD has no effect on it.
#run: cc -E divide.ssa
#run: cc -O1 -MD divide.ssa
#run: emu --system pep10 --max-steps 10000 a.out --mmo charOut=-
# cc converts general IL to SSA form at -O0, even with --opt-disable=ssa.
#run: cc -c --opt-disable=ssa general.ssa
#run: il --passes=tac -o tac.ssa divide.ssa
#run: not cc -c tac.ssa

7
tac\.ssa: error: cannot compile IL in tac form
