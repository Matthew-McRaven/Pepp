#...
define @even\(%a: s16, %b: s16\) -> s16 \{
#...
  %2 = add %0, %1 : .*
  %3 = ext\.s16 %2 : .*
  %4 = load\.s16 %b\.addr : .*
  %5 = div %3, %4 : .*
  %6 = ext\.s16 %5 : .*
  %7 = sar %6, 1 : .*
  %8 = neg %7 : .*
  %9 = ext\.s16 %8 : .*
  ret %9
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
define @convert\(%i: i32\) -> i32 \{
#...
  %1 = shl %0, 23 : .*
  %2 = sar %1, 23 : .*
  ret %2
\}
define @unnamed\(\.\.\.\) -> i32 \{
#...
  %2 = load %0 : .*
  %3 = ext\.s8 1 : .*
  %4 = call @unnamed\(%3\) : \(\.\.\., i32\) -> i32
#...
