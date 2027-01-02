#name: c sample bubble_sort
#run: cc -o bubble_sort.elf bubble_sort.c pep10_io.c
#run: emu --system pep10 --max-steps 30000000 --print-steps bubble_sort.elf --mmo charOut=out.txt
#cmp: out.txt bubble_sort.txt
steps: [1-9][0-9]*
