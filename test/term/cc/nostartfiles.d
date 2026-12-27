#name: cc needs main only if it links the startup file
# quadruple.pep defines no main.
#run: cc -nostartfiles quadruple.pep
#run: cc -nostdlib quadruple.pep
#run: not cc quadruple.pep
#run: not cc -nodefaultlibs quadruple.pep

#...
error: crt1.o:\(\.text\+0x[0-9a-f]+\): undefined reference to `main'
#...
error: crt1.o:\(\.text\+0x[0-9a-f]+\): undefined reference to `main'
