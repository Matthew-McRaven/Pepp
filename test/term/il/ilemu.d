#name: ilemu runs a function before and after promote, ssa and legalization
#run: ilemu --entry=test collatz.ssa
#run: il --passes=promote,ssa -o collatz.out.ssa collatz.ssa
#run: ilemu --entry=test collatz.out.ssa
#run: ilemu collatz.out.ssa
#run: il --passes=ssa,expand_libcalls,expand_wide_integers -o collatz.wide.ssa collatz.ssa
#run: ilemu --print-steps collatz.wide.ssa

178
steps: [0-9]+
