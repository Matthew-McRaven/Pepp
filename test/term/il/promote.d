#name: il prints a rerun command line after a failed pass
#run: not il -march rv32 --passes=remove_unreachable_blocks,ssa,promote --verify-determinism --verify-round-trip self_use.ssa

Program arguments: pepp-term il -march rv32 self_use\.ssa --passes=remove_unreachable_blocks,ssa --verify-determinism --verify-round-trip
self_use\.ssa: error: @f: Value %x may be used uninitialized \(after ssa\)
