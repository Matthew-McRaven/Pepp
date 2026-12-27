# Compiler corpus

`manifest.json` lists the C programs used to measure the compiler. Harnesses find programs through the manifest, never
by listing a directory. Run each subcommand below as `python3 test/corpus SUBCOMMAND` from the repository's root.

`list` prints the programs, and `check` compiles each one, runs it in `ilemu` and compares the result of `main`. With
`--emu`, it also runs the program on the Pep/10 simulator. `count` prints the IL counters after each pass. It also runs
the final IL in `ilemu` and reports the number of executed instructions and jumps as `steps`. With `--emu`, it adds the
size of the Pep/10 code as `text_bytes`, the number of Pep/10 instructions executed as `emu_steps`, and the maximum
number of stack bytes used by the user program, without those of the OS, as `stack_usage`. With `--each-pass`, it also
measures these after each optional pass, and prints the harmonic mean of each pass's before / after ratios. With
`--codegen-passes`, it prints the counters after every pass run by `cc` for Pep/10, and omits `steps`. `compare` reads
two files written by `count --save`. For each counter that changed, it prints the programs' counts and the harmonic
means of their before / after ratios, one for the benchmarks and one for the other programs. For a counter found in only
one file, it prints a single line instead. `pass-summary` reads one file written by `count --save` with `--each-pass` or
`--without-each-pass`. For each pass, it prints the delta of the programs' total and the worst regressions.
`python3 test/corpus check --help` and `count --help` show how to select programs, pass flags to `cc` and keep the IL
and assembly.

Each entry gives a `name`, a `source` path relative to this directory, and either the `result` returned by `main` or
the `io` fixture directories of a program that reads and writes characters. For an entry with `skip`, harnesses report
the reason instead of running the program. `"benchmark": true` marks a program written independently of the compiler's
passes. `compare` averages these programs apart from the others.

The programs in `programs/` do no input or output, and report only through `main`'s result. A program includes the
standard header of each library function it calls. Add a missing function to `core/crt/libc/`, and declare it in the
matching header of `core/crt/builtin/`. Each program has a comment saying what it exercises. In a program adapted from
another project, the upstream header and then a notice come before that comment. The notice gives the source commit, the
date and every change. A later edit of such a file must update the list and the date. When you add a program, keep every
`int` within 16 bits and every `long` within 32, then copy its result from `make results` into `manifest.json`. The
manifest points at the book figures in `data/books/cs5e` instead of copying them.

`compiler_rt.c` compares each Pep/10 assembly routine in `core/crt/compiler-rt/pep10/` with its C version. `mutate`
runs it, and CTest does so as `corpus/compiler_rt`. `mutate ROUTINE` also replaces each instruction of the routine by
`NOP` in turn, and lists the surviving mutants, i.e., the replacements with which every result still matches. Run it
after changing a routine or the values that test it. `mutate --help` explains the output. For a new routine, add to
`compiler_rt.c` the `#define` and `#undef` that rename its C version, an include of the C file, and the values and
comparison that test it. Add a new check function to the `checks` array in `main`. `compiler_rt.c` is not in
`manifest.json`, since `count` would add its counters to the means.
