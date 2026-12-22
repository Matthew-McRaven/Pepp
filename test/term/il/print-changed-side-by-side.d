#name: il prints changed functions in side-by-side columns
#run: not il --passes=remove_unreachable_blocks --side-by-side -o out.ssa observability.ssa
#run: il --passes=remove_unreachable_blocks --print-changed --side-by-side --truncate-at=12 --filter-functions=main -o out.ssa observability.ssa

; \*\*\* IL Diff After remove_unreachable_blocks on @main \*\*\*
--- @main \(before\)
\+\+\+ @main \(after\)
define @m\.\.\.   define @m\.\.\.
\^start: {8}\^start:
  ret 0 {8}  ret 0
 {13}<
\^dead: {7}<
  ret 1 {6}<
\} {14}\}
