#name: il --build-ssa reports a use not dominated by its definition
#run: il --build-ssa collatz.ssa
#run: not il --build-ssa self_use.ssa

self_use\.ssa: error: @f \^start: The definition of %x does not dominate a use
