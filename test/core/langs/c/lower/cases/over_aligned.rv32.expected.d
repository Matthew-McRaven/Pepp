#...
!struct\.wide = \{ \[16 x i8\] \} \{align = 8\}
#...
define @argument\(%list: i32\) -> i32 \{
\^bb0:
  %list\.addr = alloc 4 \{align = 4\} : .*
  %tmp = alloc 24 \{align = 8\} : .*
  %0 = add %tmp, 15 : .*
  %1 = and %0, -16 : .*
  store %list, %list\.addr : .*
  %2 = load %list\.addr : .*
  %3 = add %2, 7 : .*
  %4 = and %3, -8 : .*
  %5 = add %4, 16 : .*
  store %5, %list\.addr : .*
  blit %4, %1 \{size = 16, align = 8\} : .*
#...
