#...
define @assign_value\(%p: i32\) -> i32 \{
#...
  %1 = load\.u8 %0 : .*
  %2 = and %1, 248 : .*
  %3 = and 5, 7 : .*
  %4 = or %2, %3 : .*
  store\.i8 %4, %0 : .*
  %5 = shl 5, 29 : .*
  %6 = sar %5, 29 : .*
  ret %6
\}
define @fill_byte\(%p: i32, %x: i32\) \{
#...
  %2 = add %1, 1 : .*
  store\.i8 %0, %2 : .*
#...
define @add_volatile\(\) \{
\^bb0:
  %0 = add @v, 1 : .*
  %1 = load\.s16 %0 \{volatile\} : .*
  %2 = shl %1, 20 : .*
  %3 = sar %2, 20 : .*
  %4 = add %3, 1 : .*
  %5 = load\.u16 %0 \{volatile\} : .*
  %6 = and %5, 61440 : .*
  %7 = and %4, 4095 : .*
  %8 = or %6, %7 : .*
  store\.i16 %8, %0 \{volatile\} : .*
#...
define @assign_wide\(%p: i32, %x: i64\) -> i64 \{
#...
  %\d+ = trunc %\d+ : \(i64\) -> i32
  store\.i16 .*
  %\d+ = shl %\d+, 48 : .*
  %\d+ = sar %\d+, 48 : .*
  ret %\d+
\}
#...
define @keep_member\(%p: i32, %x: i32\) \{
#...
  store\.i16 %0, %1 : .*
  %2 = add %1, 2 : .*
  %3 = shr %0, 16 : .*
  %4 = load\.u8 %2 : .*
#...
  store\.i8 %7, %2 : .*
#...
define @split_nine_bytes\(%p: i32, %x: i64\) \{
#...
  %5 = shl %4, 5 : .*
#...
  store %6, %1 : .*
  %7 = add %1, 8 : .*
  %8 = shr %0, 59 : .*
#...
  store\.i8 %13, %7 : .*
#...
