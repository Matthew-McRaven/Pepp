#name: il prints diffs and statistics for changed passes
#run: il --passes=remove_unreachable_blocks,remove_unreachable_blocks --print-changed --stats -o out.ssa observability.ssa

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
