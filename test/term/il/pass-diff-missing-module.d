#name: pass-diff requires the module preamble
#run: il --passes=remove_unreachable_blocks --print-after-all --filter-functions=main --save-log=passes.json -o out.ssa observability.ssa
#run: not pass-diff passes.json --from=1 --to=1

#...
error: run 1 \(remove_unreachable_blocks\) module preamble has no captured IL
