#name: il --passes=ssa reports a use not dominated by its definition
#run: il --passes=ssa collatz.ssa
#run: not il --passes=ssa self_use.ssa

self_use\.ssa: error: @f \^start: The definition of %x does not dominate a use \(after ssa\)
