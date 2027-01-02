#name: cpp selects the target macros with -march, and defaults to Pep/10
#run: cpp -P targets.c
#run: cpp -march rv32 -P targets.c

int target = 2;
int target = 32;
