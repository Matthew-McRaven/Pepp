#name: pass-diff compares a function in a filtered log
#run: il --passes=remove_unreachable_blocks --print-changed --filter-functions=main --save-log=passes.json -o out.ssa observability.ssa
#run: pass-diff passes.json --from=0 --to=1 --function=main

--- run 0 \(input\) @main
\+\+\+ run 1 \(remove_unreachable_blocks\) @main
@@ -1,7 \+1,4 @@
 define @main\(\) -> i16 \{
 \^start:
   ret 0
-
-\^dead:
-  ret 1
 \}
