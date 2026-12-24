#name: cc runs the peephole pass at -O1 and above, and -fpeephole2 or -fno-peephole2 overrides that default
#run: cc -O1 -S -o - peephole.c
#run: cc -O1 -fno-peephole2 -S -o - peephole.c
#run: cc -fno-peephole2 -fpeephole2 -S -o - peephole.c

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
         LDWA    0,i
         STWA    second,d
         RET
#...
clear:
         LDWA    0,i
         STWA    first,d
         STWA    second,d
         RET
#...
