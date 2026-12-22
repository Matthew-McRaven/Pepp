#name: il runs no pass with a pass limit of 0
#run: il --passes=remove_unreachable_blocks --pass-limit=0 --print-changed -o out.ssa observability.ssa

BISECT: NOT running pass \(1\) remove_unreachable_blocks
