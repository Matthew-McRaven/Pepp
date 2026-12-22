#name: ilemu runs a function before and after promote and ssa
#run: ilemu --entry=test collatz.ssa
#run: il --passes=promote,ssa -o collatz.out.ssa collatz.ssa
#run: ilemu --entry=test collatz.out.ssa
#run: ilemu collatz.out.ssa

178
