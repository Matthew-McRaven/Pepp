#name: tac prints unified and side-by-side diffs of changed functions, and counters
#run: not tac --passes=simplcfg --side-by-side -o out.pept observability.pept
#run: tac --passes=simplcfg --print-changed --side-by-side --truncate-at=12 --diff-context=1 --filter-print-funcs=main -o out.pept observability.pept
#run: tac --passes=simplcfg,simplcfg --verify-each --print-changed --stats -o out.pept observability.pept

#...
--side-by-side requires --print-changed
; \*\*\* IL Diff After simplcfg on @main \*\*\*
--- @main \(before\)
\+\+\+ @main \(after\)
@@ -2,5 \+2,2 @@
\^start: {8}\^start:
  jump \^end  <
 {13}<
\^end: {8}<
  ret 0 {8}  ret 0
; \*\*\* IL Diff After simplcfg on @main \*\*\*
--- @main \(before\)
\+\+\+ @main \(after\)
@@ -1,7 \+1,4 @@
 define @main\(\) -> i16 \{
 \^start:
-  jump \^end
-
-\^end:
   ret 0
 \}
simplcfg @main: blocks 2 -> 1 \(-1\)
simplcfg @main: jump 1 -> 0 \(-1\)
simplcfg @main: blocks_merged 1
