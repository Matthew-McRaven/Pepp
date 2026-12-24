#name: c sample int64
#run: cc -o int64.elf int64.c pep10_io.c
#run: emu --system pep10 --max-steps 30000000 int64.elf --mmo charOut=out.txt
#cmp: out.txt int64.txt
