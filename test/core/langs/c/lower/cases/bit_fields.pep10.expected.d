#...
define @f\(%p: i16\) -> i16 \{
\^bb0:
  %p\.addr = alloc 2 \{align = 2\} : .*
  store %p, %p\.addr : .*
  %0 = load %p\.addr : .*
  %1 = load\.s8 %0 : .*
  %2 = sar %1, 5 : .*
  %3 = load %p\.addr : .*
  %4 = load\.u8 %3 : .*
  %5 = and %4, 31 : .*
  %6 = add %2, %5 : .*
  %7 = load %p\.addr : .*
  %8 = add %7, 1 : .*
  %9 = load\.s8 %8 : .*
  %10 = add %6, %9 : .*
  ret %10
\}
define @l\(%p: i16\) -> i32 \{
#...
  %0 = load %p\.addr : .*
  %1 = add %0, 2 : .*
  %2 = load\.s8 %1 : .*
  %3 = sar %2, 3 : .*
  %4 = ext\.s16 %3 : \(i16\) -> i32
  ret %4
\}
define @g\(\) -> i16 \{
\^bb0:
  %0 = add @v, 2 : .*
  %1 = load %0 \{volatile\} : .*
  %2 = sar %1, 4 : .*
  ret %2
\}
define @q\(%p: i16\) -> i64 \{
#...
  %0 = load %p\.addr : .*
  %1 = load %0 : \(i16\) -> i64
  %2 = shl %1, 16 : .*
  %3 = sar %2, 24 : .*
  ret %3
\}
define @r\(\) -> i16 \{
#...
  %\d+ = load\.u8 .*
  %\d+ = shr %\d+, 3 : .*
  %\d+ = and %\d+, 15 : .*
  ret %\d+
\}
