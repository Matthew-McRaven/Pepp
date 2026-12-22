#name: cc derives its pass list from the optimization level and target
#run: cc -O1 --print-pipeline-passes observability.c

promote,ssa,loadopt,coalesce,simplcfg,gcm,expand_libcalls,expand_wide_integers
