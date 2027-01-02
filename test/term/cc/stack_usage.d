#name: emu reports the most stack used by a program
#run: cc -o stack_usage.elf stack_usage.pep
#run: emu --system pep10 --max-steps 10000 --print-steps --print-stack-usage stack_usage.elf
#run: cc -o return_one.elf return_one.pep
#run: emu --system pep10 --max-steps 10000 --print-stack-usage return_one.elf
#run: not emu --system rv32i --print-stack-usage stack_usage.elf

# _start pushes 2 bytes for argv, and its CALL of main pushes 2. main's SUBSP takes 6, and its CALL of leaf pushes 2.
steps: [0-9]+
stack usage: 12
# Only _start's pushes. After _start returns, the OS pushes 8 bytes below the entry SP to report main's return value.
stack usage: 4
Error: --print-stack-usage needs a system with a Pep CPU
