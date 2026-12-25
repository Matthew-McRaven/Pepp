#name: c sample fib
#run: cc -o fib.elf fib.c pep10_io.c
#run: emu --system pep10 --max-steps 30000000 --print-steps fib.elf --mmo charOut=out.txt
#cmp: out.txt fib.txt
steps: [1-9][0-9]*
