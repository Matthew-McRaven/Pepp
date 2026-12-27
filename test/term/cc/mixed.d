#name: cc links C, assembly and archive files into a program that runs
#run: cc -O1 -c divide.c
# Check that ar accepts a command's name (il) as a member.
#run: cc -O1 -c observability.c -o il
#run: ar rcs libscale.a divide.o il
# divide.o also defines main, so the test fails if the linker loads every member of the archive.
#run: cc -O1 -o mixed.elf mixed.c quadruple.pep -L. -lscale -lm
#run: emu --system pep10 --max-steps 10000 mixed.elf --mmo charOut=-

quadruple\.pep:17:1: warning: Symbol declaration too long
M
