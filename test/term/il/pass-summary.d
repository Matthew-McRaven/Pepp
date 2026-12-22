#name: il prints a summary line for each pass run
#run: il --passes=promote,ssa --pass-summary -o out.ssa pass-summary.ssa

run 0 \(input\): 3 instructions
run 1 \(promote\): \d+ ns, 2 instructions \(-1\), 1/1 functions with changed counters
run 2 \(ssa\): \d+ ns, 2 instructions \(\+0\), 0/1 functions with changed counters
total: \d+ ns, 2 instructions \(-1\)
