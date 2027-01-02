#name: cc answers GCC's queries without an input file
#run: cc --version
#run: cc -dumpversion
#run: cc -dumpmachine -march rv32
#run: cc -v
#run: not cc

cc \(Pepp\) \d+\.\d+\.\d+
\d+\.\d+\.\d+
riscv32-elf
Target: pep10-elf
Pepp version \d+\.\d+\.\d+
fatal error: no input files
compilation terminated\.
