#name: cc limits its optimization passes and still legalizes
#run: cc -O1 --pass-limit=1 --print-pipeline-passes observability.c

inline,strength_reduction,expand_libcalls,expand_wide_integers
BISECT: running pass \(1\) inline
BISECT: NOT running pass \(2\) promote
BISECT: NOT running pass \(3\) ssa
BISECT: NOT running pass \(4\) gvn
BISECT: NOT running pass \(5\) gcm
BISECT: NOT running pass \(6\) loadopt
BISECT: NOT running pass \(7\) coalesce
BISECT: NOT running pass \(8\) gvn
BISECT: NOT running pass \(9\) simplcfg
BISECT: NOT running pass \(10\) gcm
