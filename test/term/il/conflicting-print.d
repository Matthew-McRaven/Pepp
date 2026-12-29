#name: il rejects conflicting options that print IL
#run: not il --print-after=ssa --print-after-all observability.ssa
#run: not il --print-after=ssa --print-changed observability.ssa
#run: not il --print-after-all --print-changed observability.ssa

#...
(--print-after excludes --print-after-all|--print-after-all excludes --print-after)
#...
(--print-after excludes --print-changed|--print-changed excludes --print-after)
#...
(--print-after-all excludes --print-changed|--print-changed excludes --print-after-all)
