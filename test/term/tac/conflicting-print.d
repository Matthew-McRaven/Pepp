#name: tac rejects conflicting options that print IL
#run: not tac --print-after=ssa --print-after-all observability.pept
#run: not tac --print-after=ssa --print-changed observability.pept
#run: not tac --print-after-all --print-changed observability.pept

#...
(--print-after excludes --print-after-all|--print-after-all excludes --print-after)
#...
(--print-after excludes --print-changed|--print-changed excludes --print-after)
#...
(--print-after-all excludes --print-changed|--print-changed excludes --print-after-all)
