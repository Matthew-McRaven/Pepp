#name: c sample arith
#run: cc -o arith.elf arith.c pep10_io.c
#run: emu --system pep10 --max-steps 30000000 arith.elf --mmo charOut=out.txt
#cmp: out.txt arith.txt
