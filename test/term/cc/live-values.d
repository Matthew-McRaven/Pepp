#name: cc quickly allocates registers for 250 live values, and rejects 300
#run: cc -march=rv32i -O1 -S live_values.c
#run: not cc -march=rv32i -O1 -DTOO_MANY_VALUES -S live_values.c

live_values\.c: error: in function 'update': a function with this many values live at once is not supported
