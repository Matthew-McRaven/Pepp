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
  %0 = load @v \{volatile\} : .*
  %1 = shl %0, 12 : .*
  %2 = sar %1, 20 : .*
  %3 = add %2, 1 : .*
  %4 = load @v \{volatile\} : .*
  %5 = and %4, 4293918975 : .*
  %6 = and %3, 4095 : .*
  %7 = shl %6, 8 : .*
  %8 = or %5, %7 : .*
  store %8, @v \{volatile\} : .*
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
