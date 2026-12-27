#name: il saves the pass log as JSON and reports pass timings
#run: il --passes=remove_unreachable_blocks --print-changed --filter-print-funcs=main --save-log=pass.json -o out.ssa observability.ssa
#run: il --passes=remove_unreachable_blocks --print-changed --filter-print-funcs=main --time-passes --save-log=- observability.ssa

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
