#name: il --passes=ssa renames assignments and reports a read before any definition
#run: il --passes=ssa -o build_ssa.out.ssa build_ssa.ssa
#run: il --passes=ssa -o collatz.out.ssa collatz.ssa
#run: not il --passes=ssa self_use.ssa
#cmp: build_ssa.out.ssa build_ssa.expected.ssa

Program arguments: pepp-term il self_use\.ssa --passes=ssa
self_use\.ssa: error: @f: Value %x may be used uninitialized \(after ssa\)
