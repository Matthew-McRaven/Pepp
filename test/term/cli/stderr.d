#name: microasm and tex print errors to stderr
#stream: stderr
#run: not microasm -e missing/errors.txt stderr.d
#run: not tex missing

Assembly failed, check error log
Failed to open error log for writing: missing/errors\.txt
#...
0: .+
#...
Output directory does not exist: missing
