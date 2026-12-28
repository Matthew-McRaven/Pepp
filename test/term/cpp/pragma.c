#define P(x) _Pragma(#x)
before
#pragma pack(1)
#pragma STDC FP_CONTRACT ON
_Pragma("weak sym") P(message("hi"))
after
