#name: cc derives its pass list from the optimization level and target
#run: cc -O1 --print-pipeline-passes --emit-il - observability.c
#run: cc -O0 --print-pipeline-passes -S observability.c

inline,sroa,promote,ssa,gvn,gcm,tail_recursion_elimination,loadopt,coalesce,gvn,simplcfg,gcm
ssa,strength_reduction,expand_libcalls,tac,simpljmp,lowerswitch,place_blocks
