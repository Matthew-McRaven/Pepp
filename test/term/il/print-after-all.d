#name: il dumps every pass and filters functions by name
#run: il --passes=remove_unreachable_blocks,ssa --print-after-all --filter-print-funcs=helper -o out.ssa observability.ssa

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
