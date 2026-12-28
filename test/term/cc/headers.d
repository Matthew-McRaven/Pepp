#name: cc searches its built-in standard headers, which -resource-dir replaces and -nostdinc omits
#run: cc -c headers.c
#run: cc -c -std=c17 headers.c
#run: cc -c limits.c
#run: cc -c -std=c17 limits.c
#run: cc -march rv32 --emit-ast limits.ast limits.c
# C89 lacks long long, so <stddef.h>, <limits.h> and <stdint.h> must compile without it.
#run: cc -c -std=c89 -include stddef.h -include limits.h -include stdint.h divide.c
# The rule omits the compiled-in headers, which make cannot find on disk.
#run: cc -M -MP headers.c
#run: cpp -P -resource-dir resources -include from_resource_dir.h dependencies.h
#run: not cc -c -nostdinc headers.c

headers\.o: headers\.c
int from_resource_dir;
int from_header;
headers\.c:[0-9]+:[0-9]+: error: header 'assert\.h' not found
#...
