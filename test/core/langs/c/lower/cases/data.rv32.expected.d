#...
@a = global <\{ i32 1, i32 2 \}> \{align = 4\}
@p = global <\{ i32 @a\+4 \}> \{align = 4\}
@s = global <\{ i8 1, \[3 x i8\] zeroinitializer, i32 2 \}> \{align = 4\}
@k = internal constant <\{ i32 3 \}> \{align = 4\}
@u = global <\{ i32 7 \}> \{align = 4\}
@\.str = internal constant <\{ \[6 x i8\] c"hi\\x00yo\\x00" \}>
@str = global <\{ i32 @\.str \}> \{align = 4\}
@\.str\.1 = internal constant <\{ \[6 x i8\] c"a\\x00b\\x00\\x00\\x00" \}> \{align = 2\}
@over = global <\{ i8 5 \}> \{align = 64, thread_local\}
@\.compoundliteral = internal global <\{ i32 6 \}> \{align = 4096\}
@literal = global <\{ i32 @\.compoundliteral \}> \{align = 4\}
@rows = constant <\{ i8 1, i8 2 \}>
@\.compoundliteral\.1 = internal constant <\{ i8 4 \}>
@element = global <\{ i32 @\.compoundliteral\.1 \}> \{align = 4\}
@before = global <\{ i32 8 \}> \{align = 8\}
@after = global <\{ i32 9 \}> \{align = 8\}
@one = internal constant <\{ i32 1, i32 2 \}> \{align = 4\}
@copy = internal global <\{ i32 1, i32 2 \}> \{align = 4\}
@pairs = global <\{ i32 1, i32 2, i32 3, \[4 x i8\] zeroinitializer \}> \{align = 4\}
@flags = global <\{ i8 0, i8 1, i8 1, i8 0, i8 1 \}>
@t = global <\{ \[4 x i8\] zeroinitializer \}> \{align = 4\}
@none = global <\{ \[4 x i8\] zeroinitializer \}> \{align = 8\}
define @greet\(\) -> i32 \{
\^bb0:
  ret @\.str
#...
