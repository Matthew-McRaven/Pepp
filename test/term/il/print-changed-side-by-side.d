#name: il prints changed functions in side-by-side columns with context
#run: not il --passes=remove_unreachable_blocks --side-by-side -o out.ssa observability.ssa
#run: il --passes=remove_unreachable_blocks --print-changed --side-by-side --truncate-at=12 --diff-context=1 --filter-print-funcs=main -o out.ssa observability.ssa

#...
--side-by-side requires --print-changed
; \*\*\* IL Diff After remove_unreachable_blocks on @main \*\*\*
--- @main \(before\)
\+\+\+ @main \(after\)
@@ -3,5 \+3,2 @@
  ret 0 {8}  ret 0
 {13}<
\^dead: {7}<
  ret 1 {6}<
\} {14}\}
