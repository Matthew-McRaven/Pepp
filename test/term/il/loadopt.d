#name: ilemu runs QBE's load programs before and after ssa and loadopt
#run: ilemu loadopt.ssa
#run: il --passes=ssa,loadopt --verify-each -o loadopt.out.ssa loadopt.ssa
#run: ilemu loadopt.out.ssa

0
0
