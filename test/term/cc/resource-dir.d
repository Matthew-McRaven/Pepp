#name: cc builds compiler-rt from -resource-dir, and rejects a bad directory or archive
#run: cc -O1 -resource-dir resources divide.c
#run: emu --system pep10 --max-steps 10000 a.out --mmo charOut=-
#run: not cc -resource-dir=resources/compiler-rt divide.c
#run: not cc -resource-dir missing divide.c
#run: not cc -resource-dir divide.c divide.c

5!
error: resources/compiler-rt: cannot build compiler-rt: compiler-rt has no source files
error: cannot find the resource directory 'missing'
error: cannot open the archive 'divide\.c': invalid ustar magic
