#name: cpp keeps pragmas and replaces _Pragma with a #pragma line
#run: cpp -P pragma.c

before
\#pragma pack\(1\)
\#pragma STDC FP_CONTRACT ON
\#pragma weak sym
\#pragma message\("hi"\)
after
