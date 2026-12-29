;A pair stays if STWX stores the sum, BREQ reads the Z of ADDX, or the access has a nonzero operand.
         ADDX    arr,i
         LDWX    0,x
         ADDX    2,s
         STWA    0,x
         LDWX    1,i
         ADDX    4,i
         LDWA    2,x
         LDWX    1,i
         ADDX    6,i
         LDWA    0,x
         STWX    0,s
         ADDX    8,i
         STBA    0,x
         BREQ    done,i
         NOTA
done:
         LDWX    1,i
         CPWA    1,i
