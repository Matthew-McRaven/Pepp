# Compiler corpus

`manifest.json` lists the C programs used to measure the compiler. Harnesses find programs through the manifest, never
by listing a directory. Run each subcommand below as `python3 test/corpus SUBCOMMAND` from the repository's root.

`list` prints the programs, and `check` compiles each one, runs it in `tacemu` and compares the result of `main`. With
`--emu`, it also runs the program on the Pep/10 simulator. `count` prints the IL counters after each pass. It also runs
the final IL in `tacemu` and reports the number of executed instructions and jumps as `steps`. With `--emu`, it adds the
size of the Pep/10 code as `text_bytes`, the number of Pep/10 instructions executed as `emu_steps`, and the maximum
number of stack bytes used by the user program, without those of the OS, as `stack_usage`. It also counts the
instructions in the program's code by addressing mode (e.g., `mode_sfx`). With `--each-pass`, it also measures these
after each optional pass, and prints the harmonic mean of each pass's before / after ratios, except for the addressing
modes. With `--codegen-passes`, it prints the counters after every pass run by `cc` for Pep/10, and omits `steps`.
`compare` reads two files written by `count --save`. For each counter that changed, it prints the programs' counts and
the harmonic means of their before / after ratios, one for the benchmarks and one for the other programs. For a counter
found in only one file, it prints a single line instead. `pass-summary` reads one file written by `count --save` with
`--each-pass` or `--without-each-pass`. For each pass, it prints the delta of the programs' total and the worst
regressions. `python3 test/corpus check --help` and `count --help` show how to select programs, pass flags to `cc` and
keep the IL and assembly.

`build-libraries` writes the OS and the libraries used by `check` and `torture` to a directory. With `--libraries DIR`,
both use the files in DIR instead of building them on each run.

`torture` compiles C files (e.g., GCC's torture tests) for `rv32` and Pep/10, and runs them. A test passes if it exits
with status 0. A file's DejaGnu directives can skip the test on a target, or mark a failure to compile or link it as
expected. `torture --help` explains the directives and the output. It runs one test after another.

The CMake option `PEPP_TEST_PARTITIONS` selects the corpus and torture tests registered with CTest. By default, it holds
only `corpus`, i.e., the tests using programs of `manifest.json`. To add GCC's torture tests, configure with
`-D "PEPP_TEST_PARTITIONS=corpus;gcc.c-torture/execute;gcc.c-torture/compile"`. CMake finds them in the submodule
`test/3rd/pepp-test`, or in the checkout given by `PEPP_TEST_DIR`. If the submodule is not checked out, CTest reports
one skipped test per partition. CTest runs `corpus/compiler_rt` in any case. Setting
`PEPP_TEST_DIR` alone registers no torture test.

To register a new directory of `Pepp-Test`, add it to `_partitions` in `CMakeLists.txt`, and update the submodule to a
commit holding it. The fuzz container and the sanitizer job run the partitions listed in `scripts/fuzz` and
`.github/workflows/build_sanitizers.yml`.

CTest has one entry per torture test, for both targets and both levels. An entry of `execute` also runs its test on the
simulator, except in Debug builds, and an entry of `compile` only compiles it. Of all the tests, only the torture
entries turn off AddressSanitizer's leak check.

- `ctest -L gcc.c-torture -j16` runs every torture test, and `ctest -L gcc.c-torture/execute -j16` one directory.
- `ctest -R 'execute/pr68532$' -V` runs one test and shows its verdicts.
- `ctest --rerun-failed --output-on-failure` runs the failed tests again.

After a full run, `torture-summary build/Testing/Temporary/LastTest.log` counts the runs by verdict, and lists those
with `FAIL`, `UNSUPPORTED` or `XPASS`. Unlike `torture`, it does not count the failures by first error.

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

`compiler_rt.c` compares each Pep/10 assembly routine in `core/crt/compiler-rt/pep10/` with its C version. `mutate` runs
it for Pep/10 and again for RV32, where it compares the C versions with `tacemu`'s operators. CTest runs `mutate` as
`corpus/compiler_rt`. `mutate ROUTINE` also replaces each instruction of the routine by `NOP` in turn, and lists the
surviving mutants, i.e., the replacements with which every result still matches. Run it after changing a routine or the
values that test it. `mutate --help` explains the output. For a new routine, add to `compiler_rt.c` the `#define` and
`#undef` that rename its C version, an include of the C file, and the values and comparison that test it. Add a new
check function to the `checks` array in `main`. `compiler_rt.c` is not in `manifest.json`, since `count` would add its
counters to the means.

`verify-dwarf` links each program with `cc -g`, and checks its debug information with `llvm-dwarfdump --verify` and GNU
`readelf --debug-dump=info`. It also compares the size of each function with its `DW_AT_high_pc`, and the location of
each parameter and local with the `.EQUATE` for its stack slot. At `-O0`, it compares the address ranges of each lexical
block with the instructions using its locals. It accepts a wrong range unless a missing instruction uses one of the
block's locals or an extra one uses a local of an unrelated block. Run it in `scripts/fuzz shell`, which has both tools.
It exits with 1 if a program fails, and with 2 if a tool is missing. This check may move out of the corpus tool, since
it does not measure the compiler.

## Coverage

A list may omit programs.

| C feature | Programs |
|---|---|
| Recursion outside tail position | `factorial`, `fib`, `accumulate`, `tarai` |
| Tail recursion | `deep_tail`, `tail_calls` |
| Mutual recursion | `even_odd` (both calls in tail position), `regex`, `ubasic` |
| Large arrays in disjoint block scopes, or live together | `disjoint_arrays` |
| `switch` with 4 or more cases covering at least 40% of their value range | `stack_vm`, `picojpeg`, `ubasic`, `wide_switch` |
| `switch` with fewer than 4 cases | `regex`, `g723_enc`, `nettle_sha256` |
| `switch` with cases covering under 40% of their value range | `tokens`, `jsmn`, `picojpeg` |
| `switch` on a `long` or `long long` | `wide_switch`, `umm_malloc` |
| Records of 4 bytes passed or returned by value | `points`, `wikisort` |
| Records over 4 bytes passed or returned by value | `wide_records`, `av_reduce`, `f64_div` |
| `union` | `union_views`, `f64_div`, `bitcount`, `umm_malloc` |
| 64-bit `+`, `-`, comparisons and bitwise operators | programs using `long long` (e.g., `compare_wide`) |
| 64-bit `*` | `bit_precise`, `aha_mont64` |
| 64-bit `/` and `%` | `divide` and `av_reduce` (signed), `divide` and `pcg_variants` (unsigned) |
| 64-bit shifts | `shifts`, `libfixmath` |
| 32-bit `*`, `/` and `%` | many programs using `long` (e.g., `divide`) |
| `_BitInt` of 16, 32 and 64 bits | `bit_precise`, `shifts`, `union_views` |
| Function pointers | `dispatch`, `wide_records`, `wikisort`, `picojpeg` |
| `volatile` scalars | `volatile_port`, `lift`, `g723_enc`, `ndes` |
| `goto` | `jsmn`, `divmnu64`, `parse_ubx`, `umm_malloc` |
| `do` loops | `load_pre`, `picojpeg`, `regex` |
| Comma operator | `edn`, `ndes`, `lift` |
| Variadic functions | `variadic` |
| Variably modified types | `variably_modified` |
| Bit-fields | `bit_fields` |
| `volatile` records and arrays | none |
| Floating point | none |
| `printf` and `scanf` | none (the manifest skips the book figures calling them) |
| Several source files in one program | none |

The next table lists the pass counters and `core/crt/compiler-rt` routines reached by fewer than three programs at
`-O1`. A routine's programs are those calling it from their own code. Only other division routines call
`__udivmodhi4`, `__udivmodsi4` and `__udivmoddi4`, and at least three programs reach each of them that way. At least
one program reaches every counter and routine. The table omits passes with no counter of their own
(e.g., `lowerswitch`).

| Counter or routine | Programs |
|---|---|
| `__divdi3`, `__moddi3` | `av_reduce`, `divide` |
| `__udivhi3` | `divide`, `isqrt` |
| `__umodhi3` | `divide`, `parse_ubx` |
| `__umoddi3` | `divide`, `pcg_variants` |
