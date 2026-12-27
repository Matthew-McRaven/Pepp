#name: cc -nostdlib leaves out the startup file and every library not passed with -l
#run: not cc -O1 -nostdlib -o divide.elf divide.c
#run: not cc -O1 -nostdlib -o divide.elf divide.c -lgcc

error: divide.o:\(\.text\+0x[0-9a-f]+\): undefined reference to `__divhi3'
error: divide.o:\(\.text\+0x[0-9a-f]+\): undefined reference to `charOut'
error: divide.o:\(\.text\+0x[0-9a-f]+\): undefined reference to `charOut'
