#...
define @parameters\(.*
#...
  store %c, %c\.addr : \(i16, i16\) -> \(\)
  %0 = call @size\(1\) : \(i16\) -> i16
  store %0, %__vla_expr : \(i16, i16\) -> \(\)
  %1 = call @size\(2\) : \(i16\) -> i16
  store %1, %__vla_expr\.1 : \(i16, i16\) -> \(\)
  %2 = call @size\(3\) : \(i16\) -> i16
  %3 = load %b\.addr : \(i16\) -> i16
  ret
#...
define @places\(.*
#...
  %0 = call @size\(1\) : \(i16\) -> i16
  store %0, %__vla_expr : \(i16, i16\) -> \(\)
  %1 = load %p\.addr : \(i16\) -> i16
  store %1, %a : \(i16, i16\) -> \(\)
  %2 = load %p\.addr : \(i16\) -> i16
  store %2, %b : \(i16, i16\) -> \(\)
  %3 = call @size\(2\) : \(i16\) -> i16
  store %3, %__vla_expr\.1 : \(i16, i16\) -> \(\)
  %4 = call @size\(3\) : \(i16\) -> i16
  %5 = load %a : \(i16\) -> i16
  %6 = call @size\(3\) : \(i16\) -> i16
  %7 = load %a : \(i16\) -> i16
  %8 = call @size\(4\) : \(i16\) -> i16
  %9 = call @size\(5\) : \(i16\) -> i16
#...
  %11 = call @size\(6\) : \(i16\) -> i16
#...
  %13 = call @size\(7\) : \(i16\) -> i16
#...
  %18 = load %__vla_expr\.2 : \(i16\) -> i16
  %19 = call @size\(8\) : \(i16\) -> i16
  store %19, %__vla_expr\.5 : \(i16, i16\) -> \(\)
  %20 = load %__vla_expr\.5 : \(i16\) -> i16
  %21 = cmp\.eq %18, %20 : \(i16, i16\) -> i16
#...
define @initializer\(.*
#...
  %0 = call @size\(1\) : \(i16\) -> i16
#...
  %1 = call @size\(2\) : \(i16\) -> i16
#...
  %2 = load %get : \(i16\) -> i16
  %3 = call @size\(3\) : \(i16\) -> i16
  store %3, %__vla_expr\.2 : \(i16, i16\) -> \(\)
  ret
#...
define @rows\(.*
#...
  %3 = load %__vla_expr : \(i16\) -> i16
  %4 = mul %3, 2 : \(i16, i16\) -> i16
  %5 = mul %4, 3 : \(i16, i16\) -> i16
  %6 = mul %2, %5 : \(i16, i16\) -> i16
#...
  %12 = mul %11, 3 : \(i16, i16\) -> i16
  %13 = div %9, %12 : \(i16, i16\) -> i16
#...
  %17 = mul %16, 3 : \(i16, i16\) -> i16
  %18 = add %13, %17 : \(i16, i16\) -> i16
#...
