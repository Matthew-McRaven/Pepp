#name: tac rejects a log and IL output that share a destination
#run: not tac --save-log=out.pept -o ./out.pept observability.pept

error: the pass log and compiler output both use 'out\.pept'
