#name: pass-diff compares module snapshots
#run: il --passes=expand_libcalls,remove_unreachable_blocks --print-after-all --save-log=passes.json -o out.ssa observability.ssa
#run: pass-diff passes.json --from=1 --to=2

#...
--- run 1 \(expand_libcalls\)
\+\+\+ run 2 \(remove_unreachable_blocks\)
@@ -3,9 \+3,6 @@
 define @main\(\) -> i16 \{
 \^start:
   ret 0
-
-\^dead:
-  ret 1
 \}
[ ]
 define @helper\(\) -> i16 \{
