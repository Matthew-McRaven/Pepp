#...
define @m\(\) -> i16 \{
\^bb0:
  %0 = neg 8 : .*
  %1 = sar %0, 1 : .*
  %2 = rem %1, 3 : .*
  %3 = mul %2, 2 : .*
  %4 = div %3, 2 : .*
  %5 = sub %4, 1 : .*
  %6 = and %5, 6 : .*
  %7 = xor %6, 5 : .*
  %8 = or %7, -3 : .*
  ret %8
\}
define @r\(\) -> i16 \{
\^bb0:
  %0 = xor 7, -1 : .*
  %1 = udiv %0, 2 : .*
  %2 = urem %1, 4 : .*
  %3 = shr %2, 1 : .*
  ret %3
\}
define @compare\(\) -> i16 \{
\^bb0:
  %0 = cmp\.slt 1, 2 : \(i16, i16\) -> i16
  %1 = cmp\.uge 3, 4 : \(i16, i16\) -> i16
#...
  %\d+ = cmp\.eq 5, 0 : \(i16, i16\) -> i16
#...
  %\d+ = cmp\.eq 1, 2 : \(i32, i32\) -> i16
#...
  %\d+ = cmp\.eq 5, 0 : \(i32, i32\) -> i16
#...
define @s\(\) \{
\^bb0:
  %0 = load @wide : \(i16\) -> i64
  %1 = trunc %0 : \(i64\) -> i16
  %2 = load @i : .*
  %3 = shl %2, %1 : \(i16, i16\) -> i16
  store %3, @i : .*
  ret
\}
define @k\(\) -> i16 \{
\^bb0:
  %j = alloc 2 \{align = 2\} : .*
  %0 = load\.u8 @c : .*
  %1 = add %0, 300 : .*
  %2 = ext\.u8 %1 : .*
  store\.i8 %2, @c : .*
  %3 = load @i : .*
  %4 = add %3, 1 : .*
  store %4, @i : .*
  store %3, %j : .*
  %5 = load\.u8 @c : .*
  %6 = load %j : .*
  %7 = add %5, %6 : .*
  %8 = load @i : .*
  %9 = sub %8, 1 : .*
  store %9, @i : .*
  %10 = add %7, %9 : .*
  ret %10
\}
