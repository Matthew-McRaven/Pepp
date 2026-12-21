#name: c sample hello
#run: emu --system pep10 --max-steps 30000000 os.elf hello.elf --mmo charOut=out.txt
#cmp: out.txt expected.txt
#run: not emu --system pep10 --max-steps 10 os.elf hello.elf --mmo charOut=limited.txt
Error: Simulation stopped: the program did not halt within 10 ticks
