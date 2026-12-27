#name: il dumps IL after chosen passes, and filters functions by name
#run: il --passes=remove_unreachable_blocks,ssa --print-after=ssa -o out.ssa observability.ssa
#run: il --passes=remove_unreachable_blocks,ssa --print-after-all --filter-print-funcs=helper -o out.ssa observability.ssa

; \*\*\* IL Dump After ssa \*\*\*
target pep10
form ssa
define @main\(\) -> i16 \{
\^start:
  ret 0
\}
define @helper\(\) -> i16 \{
\^start:
  ret 2
\}
; \*\*\* IL Dump After remove_unreachable_blocks \*\*\*
define @helper\(\) -> i16 \{
\^start:
  ret 2
\}
; \*\*\* IL Dump After ssa \*\*\*
define @helper\(\) -> i16 \{
\^start:
  ret 2
\}
