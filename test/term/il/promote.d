#name: il packages a failed pass for replay
#run: not il --passes=promote never_stored.ssa
#run: not il --passes=remove_unreachable_blocks,promote,ssa --verify-analyses --verify-determinism --verify-round-trip --reproducer=repro.tar.zst --reproducer-log never_stored.ssa
#run: not repro repro.tar.zst

input\.ssa: error: @f \^start: Slot %s is read but never stored to \(after promote\)
