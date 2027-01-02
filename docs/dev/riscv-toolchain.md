# RISC-V assembler and linker

The `as` and `ld` commands follow GNU binutils, except as listed below.

## Linker

`ld` does not relax code. It ignores `R_RISCV_RELAX`, which GNU `as` and Clang write by default. It rejects
`R_RISCV_ALIGN`, whose padding only a relaxing linker can remove. If `ld` reports that an object needs relaxation,
assemble it again with `-mno-relax`.

`ld` concatenates string sections, while GNU `ld` merges equal strings. The addresses of strings may therefore differ.

## Assembler

A plain number as the target of a jump or branch is an offset from the instruction. `jal ra, 16` jumps 16 bytes ahead in
Pepp and LLVM, and to address 16 in GNU `as`.

`as` rejects a string with an octal escape above `\377`, an octal escape followed by 8 or 9, or an unknown escape
letter. GNU `as` silently accepts all three.

`as` rejects `.section .tdata` and `.section .tbss`, since Pepp lacks thread-local storage.

`as` does not assemble the output of `gcc -g`. It rejects `.2byte`, `.4byte`, `.8byte`, `.uleb128`, `.sleb128`,
`.file 0` and all directives starting with `.cfi_`. To link debug information from GCC, assemble its output with GNU
`as`.

GCC 15 and later write `.base64` for some strings of binary data, even without `-g`, and `as` rejects it.

GCC also writes these directives, which `as` rejects.

| Directive | Written by GCC for |
|---|---|
| `.internal`, `.protected` | A symbol with internal or protected visibility (e.g., `__attribute__((visibility("protected")))`) |
| `.weakref` | `__attribute__((weakref))` |
| `.option pic` | `-fPIC` and `-fPIE` |
| `.option arch` | `__attribute__((target("arch=+m")))` |

`as` rejects these forms, which GNU `as` accepts but GCC never writes.

| Form | Write instead |
|---|---|
| An immediate third operand of `add`, `and`, `or`, `xor`, `sll`, `srl`, `sra`, `slt` or `sltu` (e.g., `add a0, a1, 3`) | `addi a0, a1, 3` |
| `move a0, a1` | `mv a0, a1` |
| `jalr (a0)`, `jalr 4(a0)` | `jalr ra, 0(a0)`, `jalr ra, 4(a0)` |
| `jalr a1, a0`, `jalr a1, a0, 4` | `jalr a1, 0(a0)`, `jalr a1, 4(a0)` |
| `jr (a0)`, `jr 4(a0)`, `jr a0, 4` | `jalr zero, 0(a0)`, `jalr zero, 4(a0)`, `jalr zero, 4(a0)` |
| Several operands of a data directive (e.g., `.byte 1, 2`, `.string "a", "b"`) | One directive per operand |
| Several symbols after `.globl`, `.hidden`, `.local` or `.weak` (e.g., `.globl a, b`) | One directive per symbol |
| `.short 1` | `.half 1` |
| `scall`, `sbreak` | `ecall`, `ebreak` |
| `unimp` | `.word 0xc0001073` |
