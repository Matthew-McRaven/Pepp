#name: ilemu runs QBE's stack coalescing programs before and after ssa, coalesce and legalization
#run: ilemu coalesce.ssa
#run: il --passes=ssa,coalesce -o coalesce.out.ssa coalesce.ssa
#run: ilemu coalesce.out.ssa
#run: il --passes=ssa,coalesce,expand_libcalls -o coalesce.legal.ssa coalesce.ssa
#run: ilemu coalesce.legal.ssa

0
