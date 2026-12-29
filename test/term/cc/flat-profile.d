#name: emu reports the instructions executed by each function
#run: cc -g -O0 -o flat_profile.elf flat_profile.c
#run: emu --max-steps 100000 --trace-stats --flat-profile flat_profile.elf
#run: not emu --system rv32i --trace-stats --flat-profile flat_profile.elf
#run: cc -O0 -o flat_profile.elf flat_profile.c
#run: not emu --max-steps 100000 --trace-stats --flat-profile flat_profile.elf

pemu: .*
Flat profile:
  %   cumulative     self
 steps     steps    steps  name
 +[0-9.]+ +[0-9]+ +[0-9]+  __mulhi3
 +[0-9.]+ +[0-9]+ +[0-9]+  sum_of_squares
 +[0-9.]+ +[0-9]+ +[0-9]+  <operating system>
 +[0-9.]+ +[0-9]+ +[0-9]+  main
 +[0-9.]+ +[0-9]+ +[0-9]+  _start
 +[0-9.]+ +[0-9]+ +[0-9]+  _exit
Error: --flat-profile needs a system with a Pep CPU
Error: No function has debugging information\. Compile and link the program with -g to print a flat profile
