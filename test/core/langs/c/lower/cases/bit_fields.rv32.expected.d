#...
define @f\(%p: i32\) -> i32 \{
#...
  %1 = load\.s8 %0 : .*
  %2 = shl %1, 29 : .*
  %3 = sar %2, 29 : .*
  %4 = load %p\.addr : .*
  %5 = load\.u8 %4 : .*
  %6 = shr %5, 3 : .*
#...
define @l\(%p: i32\) -> i32 \{
#...
  %1 = add %0, 2 : .*
  %2 = load\.s8 %1 : .*
  %3 = shl %2, 27 : .*
  %4 = sar %3, 27 : .*
  ret %4
\}
define @g\(\) -> i32 \{
\^bb0:
  %0 = load @v \{volatile\} : .*
  %1 = shl %0, 12 : .*
  %2 = sar %1, 20 : .*
  ret %2
\}
define @q\(%p: i32\) -> i64 \{
#...
  %1 = add %0, 8 : .*
  %2 = load %1 : \(i32\) -> i64
  %3 = shl %2, 24 : .*
  %4 = sar %3, 24 : .*
  ret %4
\}
define @r\(\) -> i32 \{
#...
  %\d+ = load\.u8 .*
  %\d+ = shr %\d+, 1 : .*
  %\d+ = and %\d+, 15 : .*
  ret %\d+
\}
#...
