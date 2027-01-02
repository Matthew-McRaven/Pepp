target pep10
form ssa
!struct\.pair = .*
declare @f\(i16, i16, i16\) -> i16
declare @e\(i16\) -> i16
declare @apply\(i16\) -> i16
declare @twice\(i16\) -> i16
declare @make\(\) -> !struct\.pair
define @g\(\) -> i16 \{
\^bb0:
  %0 = call @f\(1, 2, 3\) : \(i16, i16, i16\) -> i16
  %1 = call @e\(4\) : \(i16\) -> i16
  ret %1
\}
define @v\(\) \{
\^bb0:
  store 1, @x : .*
  ret
\}
define @h\(\) -> i16 \{
\^bb0:
  call @v\(\) : \(\) -> \(\)
#...
define @k\(\) -> i16 \{
\^bb0:
  %0 = call @g\(\) : \(\) -> i16
  %1 = load @x : .*
  %2 = add %1, %0 : .*
  store %2, @x : .*
  %3 = load @x : .*
  ret %3
\}
define @m\(\) -> i16 \{
\^bb0:
  %0 = call @apply\(@twice\) : \(i16\) -> i16
  %1 = call @apply\(@twice\) : \(i16\) -> i16
#...
define @d\(\) -> i16 \{
\^bb0:
  %0 = load @fp : .*
  %1 = load @x : .*
  %2 = call %0\(%1\) : \(i16\) -> i16
  %3 = load @fp : .*
  %4 = call %3\(2\) : \(i16\) -> i16
  %5 = add %2, %4 : .*
  %6 = call @twice\(3\) : \(i16\) -> i16
#...
define @n\(\) -> i16 \{
\^bb0:
  %0 = call @make\(\) : .*
  %1 = add %0, 2 : .*
  %2 = add %1, 2 : .*
  %3 = load %2 : .*
  ret %3
\}
