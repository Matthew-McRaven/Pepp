# Compiler corpus

The tools in this directory measure and test the compiler with the C programs of `Pepp-Test`, the submodule
`test/3rd/pepp-test`. To check it out, run `git submodule update --init test/3rd/pepp-test`. To use another checkout,
set the environment variable `PEPP_TEST_DIR`, or for CTest the CMake option. The tools find programs in
`corpus/programs` and `corpus/benchmarks` of `Pepp-Test`, one per `.c` file. `manifest.json` in this directory lists the
book figures in `data/books/cs5e`. The entry of a figure gives its `io` fixture directories, and the reason why the
tools `skip` it. Run each subcommand below as `python3 test/corpus SUBCOMMAND` from the repository's root.

`list` prints the programs, and `check` compiles each one, runs it in `tacemu` and checks that `main` returns 0. With
`--emu`, it also runs the program on the Pep/10 simulator, and with `--qemu`, for rv32i under QEMU. `count` prints the
IL counters after each pass. It also runs the final IL in `tacemu` and reports the number of executed instructions and
jumps as `steps`. With `--emu`, it adds the size of the Pep/10 code as `text_bytes`, the number of Pep/10 instructions
executed as `emu_steps`, and the maximum number of stack bytes used by the user program, without those of the OS, as
`stack_usage`. It also counts the instructions in the program's code by addressing mode (e.g., `mode_sfx`). With
`--each-pass`, it also measures these after each optional pass, and prints the harmonic mean of each pass's before /
after ratios, except for the addressing modes. With `--codegen-passes`, it prints the counters after every pass run by
`cc` for Pep/10, and omits `steps`. `compare` reads two files written by `count --save`. For each counter that changed,
it prints the programs' counts and the harmonic means of their before / after ratios, one for the benchmarks and one for
the other programs. For a counter found in only one file, it prints a single line instead. `pass-summary` reads one file
written by `count --save` with `--each-pass` or `--without-each-pass`. For each pass, it prints the delta of the
programs' total and the worst regressions. `python3 test/corpus check --help` and `count --help` show how to select
programs, pass flags to `cc` and keep the IL and assembly.

`build-libraries` writes the OS and the libraries used by `check` and `torture` to a directory. With `--libraries DIR`,
both use the files in DIR instead of building them on each run.

`torture` compiles C files (e.g., GCC's torture tests) for `rv32` and Pep/10, and runs them. A test passes if it exits
with status 0. A file's DejaGnu directives can skip the test on a target, or mark a failure to compile or link it as
expected. Any link error counts as the expected failure, even one about another symbol. `torture --help` explains the
directives and the output. `torture` runs one test after another.

Each CMake option below registers the tests in one directory of `Pepp-Test` with CTest:

| Option | Directory | Default |
|---|---|---|
| `PEPP_TEST_CORPUS` | `corpus` | `ON` |
| `PEPP_TEST_GCC_TORTURE_EXECUTE` | `gcc.c-torture/execute` | `OFF` |
| `PEPP_TEST_GCC_TORTURE_COMPILE` | `gcc.c-torture/compile` | `OFF` |

To add GCC's torture tests, configure with `-D PEPP_TEST_GCC_TORTURE_EXECUTE=ON -D PEPP_TEST_GCC_TORTURE_COMPILE=ON`.

CMake finds the tests in the submodule `test/3rd/pepp-test`, or in the checkout given by `PEPP_TEST_DIR`. If the
submodule is not checked out, CTest reports one skipped test per enabled option. CTest runs `corpus/compiler_rt` in any
case. Setting `PEPP_TEST_DIR` alone registers no torture test.

To register a new directory of `Pepp-Test`, add an option and its directory to `_options` and `_directories` in
`CMakeLists.txt`, and update the submodule to a commit holding the directory. The fuzz container and the sanitizer job
turn on the options listed in `scripts/fuzz` and `.github/workflows/build_sanitizers.yml`.

CTest has one entry per torture test, for both targets and both levels. An entry of `execute` also runs its test on the
simulator, except in Debug builds, and under QEMU if CMake finds `qemu-riscv32`. An entry of `compile` only compiles
it. Of all the tests, only the torture entries turn off AddressSanitizer's leak check.

- `ctest -L gcc.c-torture -j16` runs every torture test, and `ctest -L gcc.c-torture/execute -j16` one directory.
- `ctest -R 'execute/pr68532$' -V` runs one test and shows its verdicts.
- `ctest --rerun-failed --output-on-failure` runs the failed tests again.

After a full run, `torture-summary build/Testing/Temporary/LastTest.log` counts the runs by verdict, and lists those
with `FAIL`, `UNSUPPORTED` or `XPASS`. Unlike `torture`, it does not count the failures by first error.

To add a program, follow `corpus/README.md` of `Pepp-Test`, which also lists the C features covered by the programs. If
a program calls a library function that Pepp lacks, add the function to `core/crt/libc/`, and declare it in the matching
header of `core/crt/builtin/`. Then update the submodule to a commit holding the program.

`compiler_rt.c` compares each Pep/10 assembly routine in `core/crt/compiler-rt/pep10/` with its C version. `mutate` runs
it for Pep/10 and again for RV32, where it compares the C versions with `tacemu`'s operators. CTest runs `mutate` as
`corpus/compiler_rt`. `mutate ROUTINE` also replaces each instruction of the routine by `NOP` in turn, and lists the
surviving mutants, i.e., the replacements with which every result still matches. Run it after changing a routine or the
values that test it. `mutate --help` explains the output. For a new routine, add to `compiler_rt.c` the `#define` and
`#undef` that rename its C version, an include of the C file, and the values and comparison that test it. Add a new
check function to the `checks` array in `main`. `compiler_rt.c` is not a corpus program, since `count` would add
its counters to the means.

`verify-dwarf` links each program with `cc -g`, and checks its debug information with `llvm-dwarfdump --verify` and GNU
`readelf --debug-dump=info`. It also compares the size of each function with its `DW_AT_high_pc`, and the location of
each parameter and local with the `.EQUATE` for its stack slot. At `-O0`, it compares the address ranges of each lexical
block with the instructions using its locals. It accepts a wrong range unless a missing instruction uses one of the
block's locals or an extra one uses a local of an unrelated block. Run it in `scripts/fuzz shell`, which has both tools.
It exits with 1 if a program fails, and with 2 if a tool is missing. This check may move out of the corpus tool, since
it does not measure the compiler.

## Coverage

This table lists the pass counters and `core/crt/compiler-rt` routines reached by fewer than three programs at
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
