#name: cc links a program that runs under the standard OS
# divide.c, which defines main, comes second, so the output is 7 only if cc links the startup file first.
#run: cc -O1 observability.c divide.c
#run: emu --system pep10 --max-steps 10000 a.out --mmo charOut=-

7
