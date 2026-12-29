#name: tac prints a rerun command line after a failed pass
#run: not tac -march rv32 --passes=expand_libcalls,ssa,promote --verify-each --verify-determinism --verify-roundtrip self_use.pept

Program arguments: pepp-term tac -march rv32 self_use\.pept --passes=expand_libcalls,ssa --verify-each --verify-determinism --verify-roundtrip
self_use\.pept: error: @f: Temporary %x may be used uninitialized
