#...
define @w\(\) \{
\^bb0:
  jump \^bb1
\^bb1:
  %0 = load @c : .*
  brif %0, \^bb2, \^bb7
\^bb2:
#...
  brif %\d+, \^bb3, \^bb4
\^bb3:
  jump \^bb1
\^bb4:
#...
  brif %\d+, \^bb5, \^bb6
\^bb5:
  jump \^bb7
\^bb6:
#...
  jump \^bb1
\^bb7:
  ret
\}
define @g\(\) \{
\^bb0:
  %0 = load @c : .*
  brif %0, \^bb1, \^bb2
\^bb1:
  store 1, @n : .*
  jump \^bb3
\^bb2:
  store 2, @n : .*
  jump \^bb3
\^bb3:
  ret
\}
define @s\(\) -> i16 \{
\^bb0:
  %i = alloc 2 \{align = 2\} : .*
  store 0, %i : .*
  jump \^bb1
\^bb1:
#...
  brif %\d+, \^bb2, \^bb6
\^bb2:
#...
  brif %\d+, \^bb3, \^bb4
\^bb3:
  jump \^bb5
\^bb4:
  store 5, @c : .*
  jump \^bb5
\^bb5:
  %\d+ = load %i : .*
  %\d+ = add %\d+, 1 : .*
  store %\d+, %i : .*
  %\d+ = load @c : .*
  %\d+ = add %\d+, 1 : .*
  store %\d+, @c : .*
  jump \^bb1
\^bb6:
#...
  store %\d+, @n : .*
  %\d+ = load @c : .*
  ret %\d+
\}
define @d\(\) \{
\^bb0:
  jump \^bb1
\^bb1:
#...
  brif %\d+, \^bb2, \^bb3
\^bb2:
  jump \^bb4
\^bb3:
  store 1, @c : .*
  jump \^bb4
\^bb4:
  %\d+ = load @c : .*
  brif %\d+, \^bb1, \^bb5
\^bb5:
  ret
\}
define @l\(\) \{
\^bb0:
  jump \^top
\^top:
#...
  brif %\d+, \^bb1, \^bb2
\^bb1:
  jump \^done
\^bb2:
#...
  jump \^top
\^done:
  ret
\}
define @keep\(\) -> i16 \{
#...
  store 1, %x \{volatile\} : .*
  %\d+ = load %x \{volatile\} : .*
  %1 = load %x \{volatile\} : .*
  ret %1
\}
define @dense\(\) \{
\^bb0:
  %0 = load @c : .*
  switch %0, \^sw\.default, \[2: \^sw\.bb, 0: \^sw\.bb\.1, 1: \^sw\.bb\.2\]
\^sw\.bb:
  store 3, @n : .*
  jump \^sw\.epilog
\^sw\.bb\.1:
  store 1, @n : .*
  jump \^sw\.bb\.2
\^sw\.bb\.2:
  store 2, @n : .*
  jump \^sw\.epilog
\^sw\.default:
  store 9, @n : .*
  jump \^sw\.epilog
\^sw\.epilog:
  ret
\}
define @sparse\(\) -> i16 \{
\^bb0:
  %0 = load @c : .*
  switch %0, \^sw\.epilog, \[-5: \^sw\.bb, 1000: \^sw\.bb\.1\]
\^sw\.bb:
  ret 1
\^sw\.bb\.1:
  ret 3
\^sw\.epilog:
  ret 0
\}
define @folded\(\) -> i16 \{
\^bb0:
  jump \^sw\.bb
\^sw\.bb:
  ret 5
\}
define @skipped\(\) -> i16 \{
\^bb0:
  jump \^bb1
\^bb1:
#...
  switch %\d+, \^sw\.default, \[1: \^sw\.bb\]
\^sw\.bb:
  jump \^bb1
#...
define @jumped\(\) -> i16 \{
\^bb0:
  %x = alloc 2 \{align = 2\} : .*
#...
