#...
define @f\(\) -> i16 \{
\^bb0:
  %0 = load @a : .*
  brif %0, \^bb3\(0\), \^bb1
\^bb1:
  %1 = load @b : .*
  brif %1, \^bb3\(1\), \^bb2
\^bb2:
  %2 = load @c : .*
  brif %2, \^bb3\(0\), \^bb3\(1\)
\^bb3\(%3: i16\):
  ret %3
\}
define @h\(\) -> i16 \{
\^bb0:
  %0 = load @a : .*
  brif %0, \^bb1, \^bb5
\^bb1:
  %1 = load @a : .*
  %2 = cmp\.sgt %1, 2 : .*
  brif %2, \^bb2, \^bb3
\^bb2:
  jump \^bb4\(1\)
\^bb3:
  jump \^bb4\(2\)
\^bb4\(%3: i16\):
  jump \^bb6\(%3\)
\^bb5:
  jump \^bb6\(3\)
\^bb6\(%4: i16\):
  ret %4
\}
define @k\(\) -> i16 \{
\^bb0:
  %0 = load @a : .*
  brif %0, \^bb1, \^bb2
\^bb1:
  %1 = load @b : .*
  brif %1, \^bb3, \^bb4\(0\)
\^bb2:
  brif 0, \^bb3, \^bb4\(0\)
\^bb3:
  %2 = load @b : .*
  brif %2, \^bb4\(1\), \^bb4\(0\)
\^bb4\(%3: i16\):
  ret %3
\}
define @m\(%p: i16\) \{
#...
\^bb1:
  %1 = load %p\.addr : .*
  jump \^bb3\(%1\)
\^bb2:
  %2 = call @make\(\) : .*
  jump \^bb3\(%2\)
\^bb3\(%3: i16\):
#...
  brif %5, \^bb4, \^bb5
\^bb4:
  %6 = call @f\(\) : .*
  jump \^bb6
\^bb5:
  jump \^bb6
\^bb6:
  ret
\}
