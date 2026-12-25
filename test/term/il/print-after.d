#name: il dumps IL after a selected pass
#run: il --passes=remove_unreachable_blocks,ssa --print-after=ssa -o out.ssa observability.ssa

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
