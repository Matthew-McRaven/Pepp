#name: cc rejects a resource directory without compiler-rt
#run: not cc -resource-dir=resources/compiler-rt divide.c

error: resources/compiler-rt: cannot build compiler-rt: compiler-rt has no source files
