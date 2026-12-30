#...
define @assign_value\(%p: i16\) -> i16 \{
#...
  %1 = load\.u8 %0 : .*
  %2 = and %1, 31 : .*
  %3 = and 5, 7 : .*
  %4 = shl %3, 5 : .*
  %5 = or %2, %4 : .*
  store\.i8 %5, %0 : .*
  %6 = shl 5, 13 : .*
  %7 = sar %6, 13 : .*
  ret %7
\}
define @fill_byte\(%p: i16, %x: i16\) \{
#...
  %2 = add %1, 1 : .*
  store\.i8 %0, %2 : .*
#...
define @add_volatile\(\) \{
\^bb0:
  %0 = add @v, 2 : .*
  %1 = load %0 \{volatile\} : .*
  %2 = sar %1, 4 : .*
  %3 = add %2, 1 : .*
  %4 = load %0 \{volatile\} : .*
  %5 = and %4, 15 : .*
  %6 = and %3, 4095 : .*
  %7 = shl %6, 4 : .*
  %8 = or %5, %7 : .*
  store %8, %0 \{volatile\} : .*
#...
define @assign_wide\(%p: i16, %x: i64\) -> i64 \{
#...
  %\d+ = trunc %\d+ : \(i64\) -> i16
  store .*
  %\d+ = shl %\d+, 48 : .*
  %\d+ = sar %\d+, 48 : .*
  ret %\d+
\}
define @split\(%p: i16, %x: i64\) \{
#...
  %2 = shr %0, 16 : .*
  %3 = trunc %2 : \(i64\) -> i32
  store %3, %1 : .*
  %4 = add %1, 4 : .*
  %5 = trunc %0 : \(i64\) -> i16
  store %5, %4 : .*
#...
define @keep_member\(%p: i16, %x: i32\) \{
#...
  %3 = trunc %2 : \(i32\) -> i16
  store %3, %1 : .*
  %4 = add %1, 2 : .*
#...
  %6 = load\.u8 %4 : .*
#...
  store\.i8 %10, %4 : .*
#...
define @split_nine_bytes\(%p: i16, %x: i64\) \{
#...
  %2 = shr %0, 3 : .*
#...
  store %6, %1 : .*
  %7 = add %1, 8 : .*
#...
  %11 = and %8, 7 : .*
  %12 = shl %11, 5 : .*
#...
  store\.i8 %13, %7 : .*
#...
