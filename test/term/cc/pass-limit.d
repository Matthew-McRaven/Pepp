#name: cc limits its optimization passes and still legalizes
#run: cc -O1 --pass-limit=1 --print-pipeline-passes observability.c

inline,strength_reduction,expand_libcalls,expand_wide_integers
BISECT: running pass \(1\) inline
BISECT: NOT running pass \(2\) sroa
BISECT: NOT running pass \(3\) promote
BISECT: NOT running pass \(4\) ssa
BISECT: NOT running pass \(5\) gvn
BISECT: NOT running pass \(6\) gcm
BISECT: NOT running pass \(7\) tail_recursion_elimination
BISECT: NOT running pass \(8\) loadopt
BISECT: NOT running pass \(9\) coalesce
BISECT: NOT running pass \(10\) gvn
BISECT: NOT running pass \(11\) simplcfg
BISECT: NOT running pass \(12\) gcm
