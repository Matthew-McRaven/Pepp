#name: c sample hello
#run: cc -o hello.elf hello.c pep10_io.c
#run: emu --system pep10 --max-steps 30000000 hello.elf --mmo charOut=out.txt
#cmp: out.txt hello.txt
#run: not emu --system pep10 --max-steps 10 hello.elf --mmo charOut=limited.txt
Error: Simulation stopped: the program did not halt within 10 ticks
