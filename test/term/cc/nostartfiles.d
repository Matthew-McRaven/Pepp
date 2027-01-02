#name: cc omits libraries under -nostdlib, and needs main only with the startup file
# quadruple.pep defines no main.
#run: cc -nostartfiles quadruple.pep
#run: cc -nostdlib quadruple.pep
#run: not cc quadruple.pep
#run: not cc -nodefaultlibs quadruple.pep
#run: not cc -O1 -nostdlib -o divide.elf divide.c
#run: not cc -O1 -nostdlib -o divide.elf divide.c -lgcc

#...
error: crt1.o:\(\.text\+0x[0-9a-f]+\): undefined reference to `main'
#...
error: crt1.o:\(\.text\+0x[0-9a-f]+\): undefined reference to `main'
error: divide.o:\(\.text\+0x[0-9a-f]+\): undefined reference to `__divhi3'
error: divide.o:\(\.text\+0x[0-9a-f]+\): undefined reference to `charOut'
error: divide.o:\(\.text\+0x[0-9a-f]+\): undefined reference to `charOut'
