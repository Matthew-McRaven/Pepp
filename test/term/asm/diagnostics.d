#name: asm reports an error at its line
#run: not asm -s bad.pep

#...
bad\.pep:2: .+
#...
Assembly failed for bad\.pep.*
