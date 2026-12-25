#name: pass-diff reports missing function text
#run: il --passes=remove_unreachable_blocks,remove_unreachable_blocks --print-changed --filter-functions=main --save-log=passes.json -o out.ssa observability.ssa
#run: not pass-diff passes.json --from=1 --to=3 --function=main
#run: not pass-diff passes.json --from=1 --to=2 --function=main

#...
error: run 3 is out of range for 3 runs
error: run 2 \(remove_unreachable_blocks\) @main has no captured IL
