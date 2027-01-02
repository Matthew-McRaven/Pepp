#name: cc --emit-tac writes IL before legalization, and before every pass at -O0
#run: cc --emit-tac - observability.c
#run: cc -O1 -S -o observability.s --emit-tac - observability.c

#...
  %value\.addr = alloc .*
#...
  .* = mul .*
#...
define @scale\(%value: i16\) -> i16 \{
\^bb0:
  %\d+ = mul %value, 3 : \(i16, i16\) -> i16
  ret %\d+
\}
