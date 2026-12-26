#name: cc -nostdlib leaves out the startup file, libc, compiler-rt and the symbols of the OS
#run: not cc -O1 -nostdlib -o divide.elf divide.c

error: divide.o:\(\.text\+0x[0-9a-f]+\): undefined reference to `__divhi3'
error: divide.o:\(\.text\+0x[0-9a-f]+\): undefined reference to `charOut'
