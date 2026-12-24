#name: c sample gcd
#run: cc -o gcd.elf gcd.c pep10_io.c
#run: emu --system pep10 --max-steps 30000000 gcd.elf --mmo charOut=out.txt
#cmp: out.txt gcd.txt
