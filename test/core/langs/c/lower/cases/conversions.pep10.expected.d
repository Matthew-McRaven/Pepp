#...
define @f\(%a: i16, %c: u8\) -> i16 \{
\^bb0:
  %a\.addr = alloc 2 \{align = 2\} : .*
  %c\.addr = alloc 1 \{align = 1\} : .*
  %x = alloc 2 \{align = 2\} : .*
  %y = alloc 2 \{align = 2\} : .*
  store %a, %a\.addr : .*
  store\.i8 %c, %c\.addr : .*
  %0 = load %a\.addr : .*
  %1 = load\.u8 %c\.addr : .*
  %2 = add %0, %1 : .*
  store %2, %y : .*
  %3 = load %x : .*
  %4 = load %y : .*
  %5 = add %3, %4 : .*
  ret %5
\}
define @n\(\) -> s8 \{
\^bb0:
  %0 = ext\.s8 300 : .*
  %1 = neg 1 : .*
  %2 = ext\.u8 %1 : .*
  %3 = add %0, %2 : .*
  %4 = cmp\.ne 2, 0 : .*
  %5 = add %3, %4 : .*
  %6 = ext\.s8 %5 : .*
  ret %6
\}
define @t\(\) -> i16 \{
\^bb0:
  %0 = neg 1 : .*
  %1 = ext\.s16 %0 : \(i16\) -> i32
  %2 = add %1, 70000 : \(i32, i32\) -> i32
  %3 = trunc %2 : \(i32\) -> i16
  ret %3
\}
define @l\(\) -> i32 \{
\^bb0:
  %0 = load @p : .*
  %1 = ext\.u16 %0 : \(i16\) -> i32
  ret %1
\}
define @d\(\) -> i32 \{
\^bb0:
  %0 = load @p : .*
  %1 = load @q : .*
  %2 = sub %0, %1 : .*
  %3 = div %2, 2 : .*
  %4 = ext\.s16 %3 : \(i16\) -> i32
  ret %4
\}
define @h\(\) -> i64 \{
\^bb0:
  %0 = add 2, 1 : \(i64, i64\) -> i64
  %1 = trunc %0 : \(i64\) -> i16
  %2 = shl 1, %1 : \(i64, i16\) -> i64
  ret %2
\}
