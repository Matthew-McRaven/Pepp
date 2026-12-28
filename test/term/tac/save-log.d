#name: tac saves the pass log as JSON and reports pass timings
#run: tac --passes=simplcfg --print-changed --filter-print-funcs=main --save-log=pass.json -o out.pept observability.pept
#run: tac --passes=simplcfg --print-changed --filter-print-funcs=main --time-passes --save-log=- observability.pept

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
