#name: tacemu runs a function before and after promote, ssa, sink_addresses and legalization
#run: tacemu --entry=test collatz.pept
#run: tac --passes=promote,ssa,sink_addresses --verify-each -o collatz.out.pept collatz.pept
#run: tacemu --entry=test collatz.out.pept
#run: tacemu collatz.out.pept
#run: tac --passes=ssa,expand_libcalls --verify-each -o collatz.legal.pept collatz.pept
#run: tacemu --print-steps collatz.legal.pept

178
178
steps: [0-9]+
