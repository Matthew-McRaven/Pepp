#name: c sample fib
#run: emu --system pep10 --max-steps 30000000 --print-steps os.elf fib.elf --mmo charOut=out.txt
#cmp: out.txt expected.txt
steps: [1-9][0-9]*
