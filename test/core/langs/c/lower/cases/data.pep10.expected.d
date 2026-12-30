#...
@a = global <\{ i16 1, i16 2 \}> \{align = 2\}
@p = global <\{ i16 @a\+2 \}> \{align = 2\}
@s = global <\{ i8 1, \[1 x i8\] zeroinitializer, i16 2 \}> \{align = 2\}
@k = internal constant <\{ i16 3 \}> \{align = 2\}
@u = global <\{ i16 7 \}> \{align = 2\}
@\.str = internal constant <\{ \[6 x i8\] c"hi\\x00yo\\x00" \}>
@str = global <\{ i16 @\.str \}> \{align = 2\}
@\.str\.1 = internal constant <\{ \[6 x i8\] c"\\x00a\\x00b\\x00\\x00" \}> \{align = 2\}
@over = global <\{ i8 5 \}> \{align = 64, thread_local\}
@\.compoundliteral = internal global <\{ i16 6 \}> \{align = 4096\}
@literal = global <\{ i16 @\.compoundliteral \}> \{align = 2\}
@rows = constant <\{ i8 1, i8 2 \}>
@\.compoundliteral\.1 = internal constant <\{ i8 4 \}>
@element = global <\{ i16 @\.compoundliteral\.1 \}> \{align = 2\}
@before = global <\{ i16 8 \}> \{align = 8\}
@after = global <\{ i16 9 \}> \{align = 8\}
@one = internal constant <\{ i16 1, i16 2 \}> \{align = 2\}
@copy = internal global <\{ i16 1, i16 2 \}> \{align = 2\}
@pairs = global <\{ i16 1, i16 2, i16 3, \[2 x i8\] zeroinitializer \}> \{align = 2\}
@flags = global <\{ i8 0, i8 1, i8 1, i8 0, i8 1 \}>
@t = global <\{ \[2 x i8\] zeroinitializer \}> \{align = 2\}
@none = global <\{ \[2 x i8\] zeroinitializer \}> \{align = 8\}
define @greet\(\) -> i16 \{
\^bb0:
  ret @\.str
#...
