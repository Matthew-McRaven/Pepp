;A pair stays if STWX stores the sum, BREQ reads the Z of ADDX, or the access has a nonzero operand.
         LDWX    arr,x
         STWA    2,sfx
         LDWX    1,i
         ADDX    4,i
         LDWA    2,x
         LDWX    1,i
         ADDX    6,i
         LDWA    0,x
         STWX    0,s
         ADDX    8,i
         STBA    0,x
         BREQ    done
         NOTA
done:
         LDWX    1,i
         CPWA    1,i
