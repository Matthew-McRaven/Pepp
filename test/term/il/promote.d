#name: il --passes=promote reports a slot read but never stored to
#run: not il --passes=promote never_stored.ssa

never_stored\.ssa: error: @f \^start: Slot %s is read but never stored to \(after promote\)
