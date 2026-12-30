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
  %0 = add @v, 1 : .*
  %1 = load\.s16 %0 \{volatile\} : .*
  %2 = shl %1, 20 : .*
  %3 = sar %2, 20 : .*
  ret %3
\}
define @q\(%p: i32\) -> i64 \{
#...
  %1 = add %0, 8 : .*
  %2 = load %1 : \(i32\) -> i32
  %3 = ext\.u32 %2 : .*
  %4 = add %1, 4 : .*
  %5 = load\.s8 %4 : .*
  %6 = ext\.s32 %5 : .*
  %7 = shl %6, 32 : .*
  %8 = or %3, %7 : .*
  ret %8
\}
define @r\(\) -> i32 \{
#...
  %\d+ = load\.u8 .*
  %\d+ = shr %\d+, 1 : .*
  %\d+ = and %\d+, 15 : .*
  ret %\d+
\}
define @load_own_bytes\(%p: i32\) -> i32 \{
#...
  %1 = load\.u16 %0 \{volatile\} : .*
  %2 = shr %1, 4 : .*
  %3 = add %0, 2 : .*
  %4 = load\.s8 %3 \{volatile\} : .*
  %5 = shl %4, 12 : .*
  %6 = or %2, %5 : .*
  ret %6
\}
#...
