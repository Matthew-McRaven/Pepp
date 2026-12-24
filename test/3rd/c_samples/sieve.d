#name: c sample sieve
#run: cc -o sieve.elf sieve.c pep10_io.c
#run: emu --system pep10 --max-steps 30000000 --trace-stats sieve.elf --mmo charOut=out.txt
#cmp: out.txt sieve.txt
pemu: .* over [1-9][0-9]* instrs .*
