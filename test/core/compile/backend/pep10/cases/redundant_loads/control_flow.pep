;The loop overwrites the slot held by A. The caller also enters at top. Nothing reaches the lines after BR top.
top:
         LDWX    3,i
         STWA    0,s
loop:
         LDWA    0,s
         STWX    0,s
         CPWX    0,i
         BRNE    loop
         LDWX    3,i
         LDWA    1,i
         BREQ    other
         LDWA    4,i
         LDWX    5,i
         BR      join
other:
         LDWA    4,i
join:
         LDWA    4,i
         LDWX    5,i
         LDWX    3,i
         BR      top
         LDWA    6,i
         LDWA    6,i
         RET
