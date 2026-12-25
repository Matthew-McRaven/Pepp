#name: il rejects a log and IL output that share a destination
#run: not il --save-log=out.ssa -o ./out.ssa observability.ssa

error: the pass log and compiler output both use 'out\.ssa'
