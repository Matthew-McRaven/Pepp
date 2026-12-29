#name: tac prints a summary line for each pass run
#run: tac --passes=promote,ssa --verify-each --pass-summary -o out.pept pass-summary.pept

run 0 \(input\): 3 instructions
run 1 \(promote\): \d+ ns, 2 instructions \(-1\), 1/1 functions changed
run 2 \(ssa\): \d+ ns, 2 instructions \(\+0\), 0/1 functions changed
total: \d+ ns, 2 instructions \(-1\)
