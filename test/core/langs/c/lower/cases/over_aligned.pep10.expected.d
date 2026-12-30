target pep10
form ssa
!struct\.wide = \{ \[16 x i8\] \} \{align = 2\}
declare @make\(\) -> !struct\.wide
@\.const = internal constant .* \{align = 2\}
define @local\(\) -> i16 \{
\^bb0:
  %a = alloc 16 \{align = 2\} : .*
  %b = alloc 2 \{align = 2\} : .*
  %0 = add %a, 15 : .*
  %1 = and %0, -16 : .*
  store 1, %1 : .*
  store 2, %b : .*
#...
define @assignment\(%w: i16\) \{
\^bb0:
  %w\.addr = alloc 2 \{align = 2\} : .*
  store %w, %w\.addr : .*
  %0 = call @make\(\) : .*
  %1 = load %w\.addr : .*
  blit %0, %1 \{size = 16, align = 8\} : .*
#...
define @parameter\(%w: i16 \{byval = !struct\.wide\}\) -> i16 \{
\^bb0:
  %w\.addr = alloc 30 \{align = 2\} : .*
  %0 = add %w\.addr, 15 : .*
  %1 = and %0, -16 : .*
  blit %w, %1 \{size = 16, align = 8\} : .*
  %2 = add %1, 1 : .*
#...
define @result\(\) -> i16 \{
\^bb0:
  %tmp = alloc 30 \{align = 2\} : .*
  %0 = add %tmp, 15 : .*
  %1 = and %0, -16 : .*
  %2 = call @make\(\) : \(\) -> !struct\.wide
  blit %2, %1 \{size = 16, align = 8\} : .*
  %3 = add %1, 1 : .*
#...
define @argument\(%list: i16\) -> i16 \{
\^bb0:
  %list\.addr = alloc 2 \{align = 2\} : .*
  %tmp = alloc 30 \{align = 2\} : .*
  %0 = add %tmp, 15 : .*
  %1 = and %0, -16 : .*
  store %list, %list\.addr : .*
  %2 = load %list\.addr : .*
  %3 = add %2, 16 : .*
  store %3, %list\.addr : .*
  blit %2, %1 \{size = 16, align = 8\} : .*
#...
