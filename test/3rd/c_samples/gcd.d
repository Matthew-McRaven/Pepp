#name: c sample gcd
#run: cc -o gcd.elf gcd.c pep10_io.c
#run: not emu --system pep10 --histogram 1 gcd.elf
#run: emu --system pep10 --max-steps 30000000 --trace-stats --histogram 2 gcd.elf --mmo charOut=out.txt
#cmp: out.txt gcd.txt
#...
--histogram requires --trace-stats
pemu: .* over [1-9][0-9]* instrs .*
length 1:
#...
length 2:
 *[0-9]+\.[0-9]{2}% +[1-9][0-9]*  [A-Z0-9]+(,[a-z]+)? ; [A-Z0-9]+(,[a-z]+)?
#...
