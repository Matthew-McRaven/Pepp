#name: cc limits its optimization passes and still legalizes
#run: cc -O1 --pass-limit=1 --print-pipeline-passes observability.c

promote,strength_reduction,expand_libcalls,expand_wide_integers
BISECT: running pass \(1\) promote
BISECT: NOT running pass \(2\) ssa
BISECT: NOT running pass \(3\) gvn
BISECT: NOT running pass \(4\) gcm
BISECT: NOT running pass \(5\) loadopt
BISECT: NOT running pass \(6\) coalesce
BISECT: NOT running pass \(7\) gvn
BISECT: NOT running pass \(8\) simplcfg
BISECT: NOT running pass \(9\) gcm
