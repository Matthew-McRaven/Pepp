#name: il --promote reports a slot read but never stored to
#run: not il --promote never_stored.ssa

never_stored\.ssa: error: @f \^start: Slot %s is read but never stored to
