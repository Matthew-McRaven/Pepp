#name: cc computes in the width of a _BitInt
#run: cc -O0 bit_int.c
#run: emu --system pep10 --max-steps 1000000 a.out
#run: cc -O1 bit_int.c
#run: emu --system pep10 --max-steps 1000000 a.out
