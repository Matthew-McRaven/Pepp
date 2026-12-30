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
  %1 = add %0, 2 : .*
  %2 = load %1 : \(i16\) -> i32
  %3 = ext\.s32 %2 : .*
  %4 = shl %3, 8 : .*
  %5 = add %1, 4 : .*
  %6 = load\.u8 %5 : .*
  %7 = ext\.u16 %6 : .*
  %8 = or %4, %7 : .*
  ret %8
\}
define @r\(\) -> i16 \{
#...
  %\d+ = load\.u8 .*
  %\d+ = shr %\d+, 3 : .*
  %\d+ = and %\d+, 15 : .*
  ret %\d+
\}
define @load_own_bytes\(%p: i16\) -> i32 \{
#...
  %1 = load %0 \{volatile\} : .*
#...
  %6 = add %0, 2 : .*
  %7 = load\.u8 %6 \{volatile\} : .*
#...
\}
define @split\(%p: i16\) -> i64 \{
#...
  %1 = load %0 : \(i16\) -> i32
  %2 = ext\.s32 %1 : .*
  %3 = shl %2, 21 : .*
  %4 = add %0, 3 : .*
  %5 = load %4 : \(i16\) -> i32
  %6 = shr %5, 3 : .*
  %7 = and %6, 2097151 : .*
  %8 = ext\.u32 %7 : .*
  %9 = or %3, %8 : .*
  ret %9
\}
