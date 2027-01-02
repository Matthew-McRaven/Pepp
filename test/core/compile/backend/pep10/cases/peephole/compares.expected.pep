;A compare stays if BRC reads its C, its operand is 1, or the line above leaves A unchanged.
         ADDA    1,i
         BREQ    done
         LDWA    0,s
         CPWA    0,i
         BRC     done
         LDWX    2,i
         LDWA    0,s
         CPWA    1,i
         CPWA    0,i
         LDWX    0,s
         CPWA    0,i
done:
         CPWA    1,i
