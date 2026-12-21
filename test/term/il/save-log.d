#name: il saves the pass log as JSON
#run: il --passes=remove_unreachable_blocks --print-changed --filter-functions=main --save-log=pass.json -o out.ssa observability.ssa
#run: il --passes=remove_unreachable_blocks --print-changed --filter-functions=main --save-log=repeat.json -o out.ssa observability.ssa
#run: il --passes=remove_unreachable_blocks --print-changed --filter-functions=main --save-log=- observability.ssa
#cmp: pass.json repeat.json

\{
  "runs": \[
#...
      "index": 0,
      "pass": "input"
#...
      "index": 1,
      "pass": "remove_unreachable_blocks"
    \}
  \]
\}
; \*\*\* IL Diff After remove_unreachable_blocks on @main \*\*\*
#...
