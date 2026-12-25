#name: c sample sieve
#run: cc -o sieve.elf sieve.c pep10_io.c
#run: not emu --system pep10 --histogram 1 sieve.elf
#run: emu --system pep10 --max-steps 30000000 --trace-stats --histogram 2 sieve.elf --mmo charOut=out.txt
#cmp: out.txt sieve.txt
#...
--histogram requires --trace-stats
pemu: .* over [1-9][0-9]* instrs .*
length 1:
#...
length 2:
 *[0-9]+\.[0-9]{2}% +[1-9][0-9]*  [A-Z0-9]+(,[a-z]+)? ; [A-Z0-9]+(,[a-z]+)?
#...
