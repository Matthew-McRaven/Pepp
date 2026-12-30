#...
@c = internal constant .*
@d = internal constant .*
@th = global <\{ i16 8 \}> \{align = 2, thread_local\}
@a\.n = internal global <\{ i16 1 \}> \{align = 2\}
@b\.n = internal global <\{ \[2 x i8\] zeroinitializer \}> \{align = 2\}
@b\.p = internal global <\{ i16 @b\.n \}> \{align = 2\}
@b\.n\.1 = internal global <\{ i16 2 \}> .*
@s = internal global .*
define internal @f\(.*
#...
define @h\(.*
#...
define available_externally @g\(.*
#...
define @k\(.*
#...
define internal @m\(.*
#...
define @i\(\) -> i16 attributes \{noinline\} \{
#...
define @a\(\) -> i16 \{
\^bb0:
  %0 = load @a\.n : .*
  %1 = add %0, 1 : .*
  store %1, @a\.n : .*
#...
define @b\(\) -> i16 \{
\^bb0:
  %0 = load @b\.p : .*
  %1 = load %0 : .*
  ret %1
\}
define @e\(\) -> i16 \{
\^bb0:
  %0 = load @x : .*
#...
