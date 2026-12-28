#...
define @f\(%a: i32, %c: u8\) -> i32 \{
\^bb0:
  %a\.addr = alloc 4 \{align = 4\} : .*
  %c\.addr = alloc 1 \{align = 1\} : .*
  %x = alloc 4 \{align = 4\} : .*
  %y = alloc 4 \{align = 4\} : .*
  store %a, %a\.addr : .*
  store\.i8 %c, %c\.addr : .*
  %0 = load %a\.addr : .*
  %1 = load\.u8 %c\.addr : .*
#...
define @n\(\) -> s8 \{
\^bb0:
  %0 = ext\.s8 300 : \(i32\) -> i32
  %1 = neg 1 : .*
  %2 = ext\.u8 %1 : \(i32\) -> i32
  %3 = add %0, %2 : .*
  %4 = cmp\.ne 2, 0 : .*
  %5 = add %3, %4 : .*
  %6 = ext\.s8 %5 : \(i32\) -> i32
  ret %6
\}
define @t\(\) -> i32 \{
\^bb0:
  %0 = neg 1 : .*
  %1 = add %0, 70000 : \(i32, i32\) -> i32
  ret %1
\}
define @l\(\) -> i32 \{
\^bb0:
  %0 = load @p : .*
  ret %0
\}
define @d\(\) -> i32 \{
\^bb0:
  %0 = load @p : .*
  %1 = load @q : .*
  %2 = sub %0, %1 : .*
  %3 = div %2, 4 : .*
  ret %3
\}
define @h\(\) -> i64 \{
\^bb0:
  %0 = add 2, 1 : \(i64, i64\) -> i64
  %1 = trunc %0 : \(i64\) -> i32
  %2 = shl 1, %1 : \(i64, i32\) -> i64
  ret %2
\}
