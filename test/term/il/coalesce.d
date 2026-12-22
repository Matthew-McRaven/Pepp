#name: ilemu runs QBE's stack coalescing programs before and after ssa, coalesce and legalization
#run: ilemu coalesce.ssa
#run: il --passes=ssa,coalesce -o coalesce.out.ssa coalesce.ssa
#run: ilemu coalesce.out.ssa
#run: il --passes=ssa,coalesce,expand_libcalls,expand_wide_integers -o coalesce.wide.ssa coalesce.ssa
#run: ilemu coalesce.wide.ssa

0
