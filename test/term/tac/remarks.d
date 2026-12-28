#name: tac prints pass remarks and counters
#run: tac --passes=promote --pass-remarks=promote --stats -o out.pept remarks.pept
#run: tac --passes=inline --pass-remarks=inline -o out.pept inline-remarks.pept

f\.c:3: remark: @f: %p stays in memory because an instruction uses its address other than to load or store through it \[promote missed SlotEscapes\]
#...
promote @f: slots_promoted 1
f\.c:1: remark: @main: @once inlined with cost 0 as its only use \[inline passed Inlined\]
f\.c:2: remark: @main: @small inlined with cost 0 and threshold 15 \[inline passed Inlined\]
f\.c:3: remark: @main: @wide not inlined because its cost 16 exceeds the threshold 15 \[inline missed TooCostly\]
