#name: ilemu runs QBE's load programs before and after ssa, loadopt and legalization
#run: ilemu loadopt.ssa
#run: il --passes=ssa,loadopt -o loadopt.out.ssa loadopt.ssa
#run: ilemu loadopt.out.ssa
#run: il --passes=ssa,loadopt,expand_libcalls -o loadopt.legal.ssa loadopt.ssa
#run: ilemu loadopt.legal.ssa

0
