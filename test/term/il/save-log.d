#name: il saves the pass log as JSON and reports pass timings
#run: il --passes=simplcfg --print-changed --filter-print-funcs=main --save-log=pass.json -o out.ssa observability.ssa
#run: il --passes=simplcfg --print-changed --filter-print-funcs=main --time-passes --save-log=- observability.ssa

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
      "pass": "simplcfg"
    \}
  \]
\}
; \*\*\* IL Diff After simplcfg on @main \*\*\*
#...
run 1 \(simplcfg\): [0-9]+ ns
