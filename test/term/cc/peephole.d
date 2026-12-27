#name: cc deletes redundant loads and runs the peephole pass from -O1, and each pass's -f option overrides that default
#run: cc -O1 -S -o - peephole.c
#run: cc -O1 -fno-peephole2 -S -o - peephole.c
#run: cc -O1 -fno-peephole2 -fno-gcse-after-reload -S -o - peephole.c
#run: cc -fno-peephole2 -fpeephole2 -S -o - peephole.c
#run: cc -fno-gcse-after-reload -fgcse-after-reload -S -o - peephole.c
#run: cc -fpeephole2 -fno-peephole2 -O1 -S -o - peephole.c

#...
clear:
         LDWA    0,i
         STWA    first,d
         STWA    second,d
         RET
#...
next_is_zero:
#...
         ADDA    1,i
         BREQ    \.L4
#...
         RET
\.L4:
#...
clear:
         LDWA    0,i
         STWA    first,d
         STWA    second,d
         RET
#...
next_is_zero:
#...
         ADDA    1,i
         CPWA    0,i
         BREQ    \.L4
#...
         BR      \.L5
\.L4:
#...
clear:
         LDWA    0,i
         STWA    first,d
         LDWA    0,i
         STWA    second,d
         RET
#...
next_is_zero:
#...
         ADDA    1,i
         CPWA    0,i
         BREQ    \.L4
#...
         BR      \.L5
\.L4:
#...
next_is_zero:
#...
         ADDA    1,i
         BREQ    \.L\d+
#...
clear:
         LDWA    0,i
         STWA    first,d
         STWA    second,d
         RET
#...
clear:
         LDWA    0,i
         STWA    first,d
         STWA    second,d
         RET
#...
next_is_zero:
#...
         ADDA    1,i
         CPWA    0,i
         BREQ    \.L4
#...
         BR      \.L5
\.L4:
#...
