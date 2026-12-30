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
#define H3(X, ...) #__VA_OPT__(X##X X##X)
#define H4(X, ...) __VA_OPT__(a X##X)##b
#define H5A(...) __VA_OPT__()/**/__VA_OPT__()
#define H5B(X) a##X##b
#define H5C(X) H5B(X)
#define CHAIN(X, ...) x##__VA_OPT__(X __VA_ARGS__)##y
H3(, 0) H4(, 1) H5C(H5A())
CHAIN(, 1 2) CHAIN(1, 2) CHAIN(1)
