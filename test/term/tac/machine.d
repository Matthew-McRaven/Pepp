#name: tac prints machine IL, which its passes, tacemu and cc reject
#run: tac --verify-each --verify-roundtrip --verify-determinism -o out.pept machine.pept
#cmp: out.pept machine.pept
#run: tac --stats --pass-summary --print-after-all -o - machine.pept
#run: not tac -O1 machine.pept
#run: not tacemu --entry=test machine.pept
#run: not cc -march=rv32i -c machine.pept

target rv32
form machine_ssa
declare @g\(i32\) -> i32
define @test\(\) -> i32 attributes \{stack = \[\[8, 4\]\]\} \{
#...
  store \$a0, \$stack\.0\+4 : .*
#...
\}
run 0 \(input\): 6 instructions
total: .* 6 instructions \(\+0\)
machine\.pept: error: run 1 \(inline\): expected non_ssa or ssa, got machine_ssa
machine\.pept: error: the interpreter does not support form machine_ssa
machine\.pept: error: cannot compile IL in machine_ssa form
