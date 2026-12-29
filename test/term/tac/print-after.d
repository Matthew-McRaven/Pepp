#name: tac dumps IL after chosen passes, and filters functions by name
#run: tac --passes=simplcfg,ssa --verify-each --print-after=ssa -o out.pept observability.pept
#run: tac --passes=simplcfg,ssa --verify-each --print-after-all --filter-print-funcs=helper -o out.pept observability.pept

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
; \*\*\* IL Dump After simplcfg \*\*\*
define @helper\(\) -> i16 \{
\^start:
  ret 2
\}
; \*\*\* IL Dump After ssa \*\*\*
define @helper\(\) -> i16 \{
\^start:
  ret 2
\}
