#name: il runs no pass with --opt-bisect=0
#run: il --passes=simplcfg --opt-bisect=0 --print-changed -o out.ssa observability.ssa

BISECT: NOT running pass \(1\) simplcfg
