#name: il --passes=ssa renames assignments and reports a use not dominated by its definition
#run: il --passes=ssa -o build_ssa.out.ssa build_ssa.ssa
#run: il --passes=ssa collatz.ssa
#run: not il --passes=ssa self_use.ssa
#cmp: build_ssa.out.ssa build_ssa.expected.ssa

self_use\.ssa: error: @f \^start: The definition of %x does not dominate a use \(after ssa\)
