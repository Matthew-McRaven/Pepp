#name: cpp reports diagnostics with file and line
#run: not cpp -DN=1 -DN=2 bad.c

<command-line>: warning: 'N' redefined
<command-line>: note: this is the location of the previous definition
bad\.c:2:1: error: forced failure
presumed\.c:100:1: error: forced failure
