;A compare stays if BRC reads its C, its operand is 1, or the line above leaves A unchanged.
         ADDA    1,i
         CPWA    0,i
         BREQ    done,i
         LDWA    0,s
         CPWA    0,i
         BRC     done,i
         LDWX    2,i
         CPWX    0x0,i
         LDWA    0,s
         CPWA    1,i
         CPWA    0,i
         LDWX    0,s
         CPWA    0,i
done:
         CPWA    1,i
