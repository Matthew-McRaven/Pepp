#name: cc links C, assembly and archive files into programs that run
# divide.c, which defines main, comes second, so the output is 7 only if cc links the startup file first.
#run: cc -O1 observability.c divide.c
#run: emu --system pep10 --max-steps 10000 a.out --mmo charOut=-
#run: cc -O1 -c divide.c
# Check that ar accepts a command's name (tac) as a member.
#run: cc -O1 -c observability.c -o tac
#run: ar rcs libscale.a divide.o tac
# divide.o also defines main, so the test fails if the linker loads every member of the archive.
#run: cc -O1 -o mixed.elf mixed.c quadruple.pep -L. -lscale -lm
#run: emu --system pep10 --max-steps 10000 mixed.elf --mmo charOut=-

7
quadruple\.pep:17:1: warning: symbol declaration too long
M
