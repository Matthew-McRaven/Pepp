#name: ilemu runs QBE's load programs before and after ssa, loadopt and legalization
#run: ilemu loadopt.ssa
#run: il --passes=ssa,loadopt -o loadopt.out.ssa loadopt.ssa
#run: ilemu loadopt.out.ssa
#run: il --passes=ssa,loadopt,expand_libcalls,expand_wide_integers -o loadopt.wide.ssa loadopt.ssa
#run: ilemu loadopt.wide.ssa

0
