#...
define @e\(\) -> i16 \{
#...
  store 1, %x : .*
  store 0, %p : .*
  store 0, %q : .*
  store %x, %p : .*
  %0 = load %p : .*
  %1 = load %0 : .*
  %2 = add %1, 1 : .*
  %3 = load %p : .*
  store %2, %3 : .*
  %4 = load %x : .*
  ret %4
\}
define @c\(\) -> i16 \{
\^bb0:
  %0 = load @p : .*
  brif %0, \^bb1, \^bb2
\^bb1:
  %1 = load @p : .*
  %2 = load @q : .*
  %3 = cmp\.ult %1, %2 : .*
  jump \^bb3\(%3\)
\^bb2:
  %4 = load @q : .*
  %5 = cmp\.eq %4, 0 : .*
  jump \^bb3\(%5\)
#...
define @a\(\) -> i16 \{
\^bb0:
  %0 = load @p : .*
  ret %0
\}
define @v\(\) \{
\^bb0:
  %0 = load @out : .*
  store 1, %0 \{volatile\} : .*
  ret
\}
define @w\(%flag: i16, %get: i16\) \{
#...
\^bb1:
  %1 = load %get\.addr : .*
  %2 = call %1\(\) : .*
  jump \^bb3
#...
define @g\(\) -> i16 \{
\^bb0:
  %0 = load @p : .*
  %1 = load @i : .*
  %2 = mul %1, 2 : .*
  %3 = add %0, %2 : .*
  %4 = load %3 : .*
  ret %4
\}
define @s\(\) -> i16 \{
\^bb0:
  %0 = load @p : .*
  %1 = add %0, 4 : .*
  store %1, @p : .*
  %2 = load @p : .*
  %3 = add %2, 2 : .*
  store %3, @p : .*
  %4 = add %2, 2 : .*
  ret %4
\}
