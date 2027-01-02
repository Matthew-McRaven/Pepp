#name: cc derives its pass list from the optimization level, target and --opt-bisect
#run: cc -O1 --print-pipeline-passes --emit-tac - observability.c
#run: cc -O0 --print-pipeline-passes -S observability.c
#run: cc -O1 --opt-bisect=1 --print-pipeline-passes --emit-tac - observability.c

inline,sroa,promote,gvn,gcm,tail_recursion_elimination,loadopt,gvn,simplcfg,gcm
strength_reduction,expand_libcalls,lowerswitch,destruct_ssa,simpljmp,place_blocks
inline
#...
