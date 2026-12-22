#name: cc limits its optimization passes and still legalizes
#run: cc -O1 --pass-limit=1 --print-pipeline-passes observability.c

promote,expand_libcalls,expand_wide_integers
BISECT: running pass \(1\) promote
BISECT: NOT running pass \(2\) ssa
BISECT: NOT running pass \(3\) loadopt
BISECT: NOT running pass \(4\) coalesce
BISECT: NOT running pass \(5\) gvn
BISECT: NOT running pass \(6\) simplcfg
BISECT: NOT running pass \(7\) gcm
