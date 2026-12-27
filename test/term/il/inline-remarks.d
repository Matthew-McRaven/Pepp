#name: il prints the remarks of inline
#run: il --passes=inline --pass-remarks=inline -o out.ssa inline-remarks.ssa

f\.c:1: remark: @main: @once inlined with cost 0 as its only use \[inline applied Inlined\]
f\.c:2: remark: @main: @small inlined with cost 0 and threshold 15 \[inline applied Inlined\]
f\.c:3: remark: @main: @wide not inlined because its cost 16 exceeds the threshold 15 \[inline missed TooCostly\]
