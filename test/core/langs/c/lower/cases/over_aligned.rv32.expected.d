#...
!struct\.wide = \{ \[32 x i8\] \} \{align = 16\}
#...
define @argument\(%list: i32\) -> i32 \{
\^bb0:
  %list\.addr = alloc 4 \{align = 4\} : .*
  %tmp = alloc 48 \{align = 16\} : .*
  %0 = add %tmp, 31 : .*
  %1 = and %0, -32 : .*
  store %list, %list\.addr : .*
  %2 = load %list\.addr : .*
  %3 = add %2, 4 : .*
  store %3, %list\.addr : .*
  %4 = load %2 : .*
  blit %4, %1 \{size = 32, align = 8\} : .*
#...
