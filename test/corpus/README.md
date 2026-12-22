# Compiler corpus

`manifest.json` lists the C programs used to measure the compiler. Harnesses find programs through the manifest, never
by listing a directory. `corpus.py list` prints the programs, and `corpus.py check` compiles each one, runs it in
`ilemu` and compares the result of `main`. `corpus.py count` prints the IL counters after each pass. It also runs the
final IL in `ilemu` and reports the number of executed instructions and jumps as `steps`. `compare_counts.py` compares
two files written by `corpus.py count --save`. For each counter that changed, it prints the programs' counts and the
harmonic mean of their before / after ratios. `corpus.py --help` shows how to select programs, pass flags to `cc` and
keep the IL and assembly.

Each entry gives a `name`, a `source` path relative to this directory, and either the `result` returned by `main` or
the `io` fixture directories of a program that reads and writes characters. For an entry with `skip`, harnesses report
the reason instead of running the program.

The programs in `programs/` report only through `main`'s result, so they need no C library. The first comment of each
says what it exercises. When you add a program, keep every `int` within 16 bits and every `long` within 32, then copy
its result from `make results` into `manifest.json`. The manifest points at the book figures in `data/books/cs5e`
instead of copying them.
