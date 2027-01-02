Tests in this sub-directory require additional dependencies to be install on your system that are not automatically added.

We install these dependencies thru CMake to limit the initial repository download size.

## Fuzzing

`scripts/fuzz` builds and runs the fuzz tests. Run it on the host, and it restarts itself in a container.

- `build` configures and builds the fuzz tests.
- `list` lists each fuzz test and its executable.
- `run RiscvParser.ParsesAnyText` fuzzes one test, then minimizes any crashing input.
- `replay FILE` prints the source text of a saved input, and `--report` adds the failure.
- `coverage Suite.Test` reports the lines of `core/core/langs` reached by the inputs saved by `run`.
- `check` builds, verifies the sanitizers, then runs every test briefly.
- `shell` opens a shell in the fuzz container.

`ctest` runs only `fuzz_smoke`, which must fail on its planted bugs.
