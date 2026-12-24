#name: cc reports each part of a C file that the backend rejects
#run: not cc -S unsupported.c

unsupported\.c: error: in function 'call_stack': a call to a stack address is not supported
unsupported\.c: error: thread storage of 'value' is not supported
