#define F(...) f(0 __VA_OPT__(,) __VA_ARGS__)
#define G(X, ...) f(0, X __VA_OPT__(,) __VA_ARGS__)
#define SDEF(name, ...) S name __VA_OPT__(= { __VA_ARGS__ })
#define EMP
#define SHOW(...) puts(#__VA_ARGS__)
#define GNU(fmt, ...) printf(fmt, ##__VA_ARGS__)
#define H2(X, Y, ...) __VA_OPT__(X##Y, ) __VA_ARGS__
F(a, b, c) F() F(EMP)
G(a, b, c) G(a, ) G(a)
SDEF(foo); SDEF(bar, 1, 2);
SHOW(The first, second,   and third items.) SHOW()
GNU("x") GNU("x", 1, 2)
H2(a, b, c, d)
