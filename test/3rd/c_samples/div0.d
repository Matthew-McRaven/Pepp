#name: c sample div0
#run: cc -o div0.elf div0.c pep10_io.c
#run: emu --system pep10 --max-steps 30000000 div0.elf --mmo charOut=out.txt
#cmp: out.txt div0.txt
