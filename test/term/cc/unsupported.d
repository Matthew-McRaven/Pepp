#name: cc reports the position and function of C code rejected by the backend
#run: not cc -S unsupported.c

unsupported\.c:19:32: error: in function 'call_stack': a call to a stack address is not supported
