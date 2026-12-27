#define foo foo
#define a b
#define b a
#define obj (obj + 1)
#define f(x) x f
#define g(x) x
#define h g(~
#define m(x) x(w)
#define w 0, 1
#define lparen (
#define call(x) [x]
#define id(x) x
foo a b obj
f(1)(2) g(g)(3) id(id)(4)
h 5) m(m)
call lparen 6) id(call lparen 7))
#undef obj
#define obj 1
obj id(obj)
