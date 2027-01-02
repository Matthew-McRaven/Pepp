#...
define @even\(%a: i16, %b: i16\) -> i16 \{
#...
  %2 = add %0, %1 : .*
  %3 = load %b\.addr : .*
  %4 = div %2, %3 : .*
  %5 = sar %4, 1 : .*
  %6 = neg %5 : .*
  ret %6
\}
define @odd\(%a: u8\) -> u8 \{
#...
  %0 = load\.u8 %a\.addr : .*
  %1 = shl %0, 2 : .*
  %2 = and %1, 127 : .*
  %3 = xor %2, -1 : .*
  %4 = and %3, 127 : .*
  %5 = load\.u8 %a\.addr : .*
  %6 = load\.u8 %a\.addr : .*
  %7 = urem %5, %6 : .*
  %8 = xor %4, %7 : .*
  ret %8
\}
define @convert\(%i: i16\) -> i32 \{
#...
  %1 = shl %0, 7 : .*
  %2 = sar %1, 7 : .*
  %3 = ext\.s16 %2 : \(i16\) -> i32
  ret %3
\}
define @unnamed\(\.\.\.\) -> i16 \{
#...
  %2 = load %0 : .*
  %3 = ext\.s8 1 : .*
  %4 = call @unnamed\(%3\) : \(\.\.\., i16\) -> i16
#...
