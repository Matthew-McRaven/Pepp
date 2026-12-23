#name: cc derives its pass list from the optimization level and target
#run: cc -O1 --print-pipeline-passes observability.c

inline,sroa,promote,ssa,gvn,gcm,loadopt,coalesce,gvn,simplcfg,gcm,strength_reduction,expand_libcalls,expand_wide_integers
