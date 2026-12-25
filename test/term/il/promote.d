#name: il packages a failed pass for replay
#run: not il --passes=remove_unreachable_blocks,ssa,promote --verify-determinism --verify-round-trip --reproducer=repro.tar.zst --reproducer-log self_use.ssa
#run: not repro repro.tar.zst

wrote reproducer 'repro\.tar\.zst'
self_use\.ssa: error: @f: Value %x may be used uninitialized \(after ssa\)
input\.ssa: error: @f: Value %x may be used uninitialized \(after ssa\)
