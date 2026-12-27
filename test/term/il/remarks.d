#name: il prints the remarks and counters of promote
#run: il --passes=promote --pass-remarks=promote --stats -o out.ssa remarks.ssa

f\.c:3: remark: @f: %p stays in memory because an instruction uses its address other than to load or store through it \[promote missed SlotEscapes\]
#...
promote @f: slots_promoted 1
