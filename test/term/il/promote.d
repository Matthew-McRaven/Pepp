#name: il prints a rerun command line after a failed pass
#run: not il -march rv32 --passes=expand_libcalls,ssa,promote --verify-each --verify-determinism --verify-roundtrip self_use.ssa

Program arguments: pepp-term il -march rv32 self_use\.ssa --passes=expand_libcalls,ssa --verify-each --verify-determinism --verify-roundtrip
self_use\.ssa: error: @f: Value %x may be used uninitialized
