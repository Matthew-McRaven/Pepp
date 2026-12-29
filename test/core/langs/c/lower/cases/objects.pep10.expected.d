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
