#name: ilemu runs a function before and after promote, ssa, sink_addresses and legalization
#run: ilemu --entry=test collatz.ssa
#run: il --passes=promote,ssa,sink_addresses --verify-each -o collatz.out.ssa collatz.ssa
#run: ilemu --entry=test collatz.out.ssa
#run: ilemu collatz.out.ssa
#run: il --passes=ssa,expand_libcalls --verify-each -o collatz.legal.ssa collatz.ssa
#run: ilemu --print-steps collatz.legal.ssa

178
178
steps: [0-9]+
