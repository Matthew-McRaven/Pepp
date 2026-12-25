#name: pass-diff truncates function text in side-by-side columns
#run: il --passes=remove_unreachable_blocks --print-changed --filter-functions=main --save-log=passes.json -o out.ssa observability.ssa
#run: pass-diff passes.json --from=0 --to=1 --function=main --side-by-side --truncate-at=12

#...
--- run 0 \(input\) @main
\+\+\+ run 1 \(remove_unreachable_blocks\) @main
@@ -1,7 \+1,4 @@
define @m\.\.\.   define @m\.\.\.
\^start: {8}\^start:
  ret 0 {8}  ret 0
 {13}<
\^dead: {7}<
  ret 1 {6}<
\} {14}\}
