#name: cc runs the passes kept by --opt-bisect and --opt-disable, and rejects a selection lacking a required pass
#run: cc -O1 --opt-bisect=1,4-5 --opt-disable=inline,sink_addresses --print-pipeline-passes observability.c
#run: not cc -O1 --opt-disable=ssa --print-pipeline-passes observability.c

ssa,gvn,gcm,strength_reduction,expand_libcalls,tac,simpljmp,lowerswitch,place_blocks
BISECT: NOT running pass \(1\) inline
BISECT: NOT running pass \(2\) sroa
BISECT: NOT running pass \(3\) promote
BISECT: running pass \(4\) ssa
BISECT: running pass \(5\) gvn
BISECT: NOT running pass \(6\) gcm
#...
BISECT: NOT running pass \(11\) gcm
#...
error: run 4 \(gvn\): expected ssa, got general
