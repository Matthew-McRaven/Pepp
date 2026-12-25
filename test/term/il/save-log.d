#name: il saves the pass log as JSON and reports pass timings
#run: il --passes=remove_unreachable_blocks --print-changed --filter-functions=main --save-log=pass.json -o out.ssa observability.ssa
#run: pass-diff pass.json --from=0 --to=1 --function=main
#run: il --passes=remove_unreachable_blocks --print-changed --filter-functions=main --time-passes --save-log=- observability.ssa

#...
--- run 0 \(input\) @main
\+\+\+ run 1 \(remove_unreachable_blocks\) @main
#...
\{
  "runs": \[
#...
      "index": 0,
      "pass": "input"
#...
      "duration_ns": [0-9]+,
#...
      "index": 1,
      "pass": "remove_unreachable_blocks"
    \}
  \]
\}
; \*\*\* IL Diff After remove_unreachable_blocks on @main \*\*\*
#...
run 1 \(remove_unreachable_blocks\): [0-9]+ ns
