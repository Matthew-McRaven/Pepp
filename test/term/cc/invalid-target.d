#name: cc and as reject an invalid -march or -mabi
#run: not cc -march rv32i -march=rv32im -S main.c
#run: not cc -march=rv32i -mabi=ilp32d -S main.c
#run: not cc -mabi=ilp32 -S main.c
#run: not cc -march=arm -S main.c
#run: not as -march=rv64i main.s
#run: not as -march=pep10 -mabi=ilp32 main.s

error: '-march=rv32im': extension 'm' is unsupported standard single letter extension
error: unrecognized argument in option '-mabi=ilp32d'
note: valid arguments to '-mabi=' are: ilp32
error: unrecognized command-line option '-mabi=ilp32'
error: unsupported target architecture 'arm' \(expected pep10, rv32 or rv32i\)
error: '-march=rv64i': ABI requires '-march=rv32'
error: unrecognized command-line option '-mabi=ilp32'
