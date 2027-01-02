#name: cc marks a function whose register assignment reached the limit
#run: cc -O1 --max-allocs-per-node=1 -S -o - observability.c

;Register assignment might be sub-optimal.
         .EXPORT scale
scale:
#...
