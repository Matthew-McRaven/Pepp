#name: cc rejects a missing resource directory
#run: not cc -resource-dir missing divide.c

error: cannot find the resource directory 'missing'
