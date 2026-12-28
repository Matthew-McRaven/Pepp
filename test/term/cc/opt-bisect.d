#name: cc runs the passes kept by --opt-bisect and --opt-disable, and rejects a selection lacking a required pass
#run: cc -O1 --opt-bisect=1,4 --opt-disable=inline,sink_addresses --print-pipeline-passes observability.c
#run: not cc -O1 --opt-disable=gcm --print-pipeline-passes observability.c

gvn,gcm,strength_reduction,expand_libcalls,lowerswitch,destruct_ssa,simpljmp,place_blocks
BISECT: NOT running pass \(1\) inline
BISECT: NOT running pass \(2\) sroa
BISECT: NOT running pass \(3\) promote
BISECT: running pass \(4\) gvn
BISECT: NOT running pass \(5\) gcm
#...
BISECT: NOT running pass \(10\) gcm
#...
error: run 5 \(tail_recursion_elimination\): expected ssa, got non_strict_ssa
