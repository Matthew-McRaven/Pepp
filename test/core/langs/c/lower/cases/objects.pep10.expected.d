#...
define @h\(\) -> i16 \{
\^bb0:
  %a = alloc 2 \{align = 2\} : .*
  %b = alloc 2 \{align = 2\} : .*
  %0 = load @g : .*
  store %0, %b : .*
  store %0, %a : .*
  %1 = load %a : .*
  ret %1
\}
define @main\(\) -> i16 \{
\^bb0:
  %x = alloc 2 \{align = 2\} : .*
  ret 1
\}
define @m\(\) -> i16 \{
\^bb0:
  ret undef
\}
define @set\(\) \{
\^bb0:
  store 1, @g : .*
  %0 = load @g : .*
  store %0, @out \{volatile\} : .*
  ret
\}
define @addr\(\) -> i16 \{
\^bb0:
  ret @g
\}
define @sum\(\) -> i16 \{
\^bb0:
  %la = alloc 4 \{align = 2\} : .*
  %0 = add %la, 2 : .*
  store 5, %0 : .*
  %1 = add %la, 2 : .*
  %2 = load %1 : .*
  %3 = add @ga, 4 : .*
  %4 = load %3 : .*
#...
define @whole\(\) -> i16 \{
\^bb0:
  ret @ga
\}
define @assign\(%x: i16, %y: i16\) \{
\^bb0:
  %x\.addr = alloc 2 \{align = 2\} : .*
  %y\.addr = alloc 2 \{align = 2\} : .*
  %tmp = alloc 4 \{align = 2\} : .*
  store %x, %x\.addr : .*
  store %y, %y\.addr : .*
  %0 = load %y\.addr : .*
  %1 = load %0 : .*
  store %1, @v \{volatile\} : .*
  %2 = add %0, 2 : .*
  %3 = add @v, 2 : .*
  %4 = load %2 : .*
  store %4, %3 \{volatile\} : .*
  %5 = load %x\.addr : .*
  blit %0, %5 \{size = 4, align = 2\} : .*
  %6 = load @v \{volatile\} : .*
  store %6, %tmp : .*
  %7 = add @v, 2 : .*
  %8 = add %tmp, 2 : .*
  %9 = load %7 \{volatile\} : .*
  store %9, %8 : .*
  ret
\}
define @initialize\(%n: i16\) \{
\^bb0:
  %n\.addr = alloc 2 \{align = 2\} : .*
  %elements = alloc 4 \{align = 2\} : .*
  %tmp = alloc 4 \{align = 2\} : .*
  store %n, %n\.addr : .*
  blit @\.const, %tmp \{size = 4, align = 2\} : .*
  %0 = load %n\.addr : .*
  store %0, %tmp \{volatile\} : .*
  %1 = load %tmp : .*
  store %1, %elements \{volatile\} : .*
  %2 = add %tmp, 2 : .*
  %3 = add %elements, 2 : .*
  %4 = load %2 : .*
  store %4, %3 \{volatile\} : .*
  ret
\}
