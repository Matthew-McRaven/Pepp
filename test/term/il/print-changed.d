#name: il prints unified and side-by-side diffs of changed functions, and counters
#run: not il --passes=remove_unreachable_blocks --side-by-side -o out.ssa observability.ssa
#run: il --passes=remove_unreachable_blocks --print-changed --side-by-side --truncate-at=12 --diff-context=1 --filter-print-funcs=main -o out.ssa observability.ssa
#run: il --passes=remove_unreachable_blocks,remove_unreachable_blocks --print-changed --stats -o out.ssa observability.ssa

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
; \*\*\* IL Diff After remove_unreachable_blocks on @main \*\*\*
--- @main \(before\)
\+\+\+ @main \(after\)
@@ -1,7 \+1,4 @@
 define @main\(\) -> i16 \{
 \^start:
   ret 0
-
-\^dead:
-  ret 1
 \}
remove_unreachable_blocks @main: blocks 2 -> 1 \(-1\)
remove_unreachable_blocks @main: ret 2 -> 1 \(-1\)
