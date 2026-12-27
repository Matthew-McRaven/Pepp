#!/usr/bin/env python3
#
# Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.

"""Run pepp-term over the programs listed in manifest.json.

  corpus.py list                          print each program, with the reason for skipping it, if any
  corpus.py check                         compile and run each program, and compare main's result with the manifest's
  corpus.py check matrix -O 0             check one program at one level (default: every program at 0 and 1)
  corpus.py check collatz --emu -- -fno-peephole2
                                          pass the flags after -- to cc
  corpus.py check collatz --keep          also write each program's IL to ./corpus/NAME.O<level>.ssa, and its Pep/10
                                          assembly to ./corpus/NAME.O<level>.pep
  corpus.py check collatz --emu           also run each program on the Pep/10 simulator
  corpus.py check --each-pass             add one optional pass at a time, and report the first that makes a
                                          program fail
  corpus.py count collatz -O 1            print collatz's IL counters after each pass, and its final IL's step count
  corpus.py count --save before.json      also save the counters to before.json, for compare_counts.py
  corpus.py count --emu                   also count the bytes of each program's Pep/10 code and the instructions it
                                          executes
  corpus.py count --emu --each-pass       also count after each optional pass, and print the mean ratio of each pass
  corpus.py count -O 1 --without-each-pass
                                          leave out one pass at a time, and print how each changes the counters

To inspect the passes, keep a program's unoptimized IL and give it to il:
  corpus.py check collatz -O 0 --keep
  pepp-term il -O1 --print-changed --side-by-side -o /dev/null corpus/collatz.O0.ssa

check and count compile core/crt/libc to IL once per run, at -O2 and without the flags after --, and link it with each
program's IL. check --keep writes the library's IL to ./corpus/libc. To run a kept IL file:
  pepp-term ilemu corpus/collatz.O0.ssa $(printf -- '--extra-module=%s ' corpus/libc/*.ssa)

check and count run the pepp-term given by --pepp-term, PEPP_TERM or PATH. In `scripts/fuzz shell`, PATH holds the fuzz
build's. Both run a skipped program only if it is named. Don't pass -c, -S or -o after --, since both choose cc's
outputs. If the backend rejects a program, --keep reports the error without failing the check. check passes -O for each
level it checks, and count only when given -O. check lets the stderr of cc and ilemu through to its own. --each-pass
limits cc with --pass-limit and discards the stderr of each command that exits with 0. cc then restores SSA form with
gcm or ssa if needed. cc legalizes the IL only for the backend, so only --emu checks legalization.

count --each-pass also adds steps, and with --emu text_bytes and emu_steps, to the input and to each optional pass. It
measures a build that runs the optional passes up to that one, then gcm or ssa if needed to restore SSA form. For
text_bytes and emu_steps, the build then runs the required passes. Each of these counters gets a table at the end, which
compares each pass with the previous pass and with no optional pass. It shows the harmonic mean of the programs' before
/ after ratios, which exceeds 1 if the counter fell. Benchmarks have their own means. If any program fails with the
passes up to some pass, that pass has no means, and those of the next pass include its effect. Programs that fail with
no optional pass are left out.

count --without-each-pass builds each program once without each optional pass, and once with all of them. With --emu,
it also leaves out sink_addresses, simpljmp and place_blocks. For each counter it prints the harmonic mean of the
programs' without / with ratios, which exceeds 1 if the pass lowers the counter, and counts the programs that change.
cc fails without ssa or the first gcm, so neither has means. Leaving out the last gcm changes nothing, since cc appends
gcm to restore SSA form. --save writes a run for each pass left out, then the full build, which is the run compared by
compare_counts.py.

--emu links each program with compiler-rt and the C library, and runs it under the Pep/10 OS, so a failure that appears
only there points to a bug in the backend, the assembler or the linker. With --keep, it also writes each executable to
./corpus. To try a change to compiler-rt or core/crt/libc without rebuilding pepp-term, run from the repository's root
and add `-- -resource-dir core/crt`.

count runs the optimization passes in il, which logs the counters. count also runs the final IL in ilemu, and lists the
number of executed instructions and jumps, including those of the C library, as the steps counter of the last pass. A
multiplication or division is one step, since il does not legalize the IL. --emu adds the counters text_bytes and
emu_steps to the last pass. text_bytes is the size of the program's code without compiler-rt and the C library, and
emu_steps is the number of Pep/10 instructions executed, including those of compiler-rt, the C library and the OS.

The exit code of check is 0 if every program that runs passes. count exits with 0 even if a program fails to compile or
run.
"""

import argparse
import collections
import concurrent.futures
import functools
import dataclasses
import json
import os
import pathlib
import re
import subprocess
import sys
import tempfile

MANIFEST = pathlib.Path(__file__).resolve().parent / "manifest.json"
CRT = MANIFEST.parents[2] / "core" / "crt"
KEEP = pathlib.Path("corpus")
LEVELS = [0, 1, 2]
# The levels check runs by default. -O2 differs from -O1 only in the register allocator's limit, so CTest runs it once.
CHECKED_LEVELS = [0, 1]


@dataclasses.dataclass
class Program:
    name: str
    source: pathlib.Path
    # main's result, or None for a program with only io fixtures.
    result: int | None
    # Why harnesses skip the program, or None.
    skip: str | None
    # True for a program written independently of the compiler's passes.
    benchmark: bool


def read_manifest(path):
    """Returns the manifest's programs. Paths in the manifest are relative to its directory."""
    data = json.loads(path.read_text())
    if data["version"] != 1: sys.exit(f"corpus.py: {path}: unsupported version {data['version']}")
    return [Program(name=entry["name"], source=path.parent / entry["source"], result=entry.get("result"),
                    skip=entry.get("skip"), benchmark=entry.get("benchmark", False)) for entry in data["programs"]]


class CommandFailed(Exception):
    """A pepp-term command that exited with an error or timed out."""


def run_pepp(pepp_term, arguments, quiet=False):
    """Runs pepp-term and returns the completed process, or raises CommandFailed. If quiet, captures stderr and appends
    it to the failure's message."""
    sys.stdout.flush()
    try:
        ran = subprocess.run([pepp_term, *map(str, arguments)], stdout=subprocess.PIPE,
                             stderr=subprocess.PIPE if quiet else None, text=True, timeout=60)
    except subprocess.TimeoutExpired:
        raise CommandFailed(f"{arguments[0]} timed out")
    if ran.returncode != 0:
        detail = f"\n{ran.stderr.rstrip()}" if ran.stderr else ""
        raise CommandFailed(f"{arguments[0]} exited with {ran.returncode}{detail}")
    return ran


def build_libc(out, arguments):
    """Compiles the C library to IL under a directory's libc/, and returns the IL files. Raises CommandFailed."""
    libc = out / "libc"
    libc.mkdir(parents=True, exist_ok=True)
    modules = []
    for source in sorted((CRT / "libc").glob("*.c")):
        modules.append(libc / f"{source.stem}.ssa")
        # cc builds its library archive at -O2 without the user's flags.
        run_pepp(arguments.pepp_term, ["cc", "-O2", "--emit-il", modules[-1], source], quiet=True)
    return modules


def run_il(il, arguments, *options, quiet):
    """Returns the completed ilemu run of the IL linked with the C library."""
    return run_pepp(arguments.pepp_term,
                    ["ilemu", *options, il, *(f"--extra-module={module}" for module in arguments.extra_modules)], quiet)


def write_assembly(program, level, asm, flags, arguments):
    """Compiles the program to Pep/10 assembly. Prints the error if the backend rejects the program."""
    # A failing cc leaves the previous file in place.
    asm.unlink(missing_ok=True)
    try:
        run_pepp(arguments.pepp_term, ["cc", *flags, "-S", "-o", asm, program.source], quiet=True)
    except CommandFailed as error:
        print(f"NOTE: {program.name} -O{level}: no assembly: {error}")


def run_executable(elf, arguments, *options, quiet):
    """Returns the completed emu run of the executable under the OS. The options go to emu."""
    return run_pepp(arguments.pepp_term, ["emu", "--system", "pep10", "--max-steps", 30_000_000, *options, elf,
                                          "--mmo", "charOut=-"], quiet)


def check_program(program, level, out, arguments, limit=None):
    """Compiles the program at the level into the output directory and interprets the IL. If --emu is given, also
    links the program and runs it on the simulator. If limit is set, runs only that many optional passes and captures
    stderr. Returns the failure, or None if main returns the expected result."""
    il = out / f"{program.name}.O{level}.ssa"
    asm = il.with_suffix(".pep")
    quiet = limit is not None
    limits = [] if limit is None else [f"--pass-limit={limit}"]
    flags = [f"-O{level}", *limits, *arguments.cc_args]
    try:
        run_pepp(arguments.pepp_term, ["cc", *flags, "--emit-il", il, program.source], quiet)
        # cc writes neither output if one fails, so the assembly takes a second run.
        if arguments.keep: write_assembly(program, level, asm, flags, arguments)
        returned = run_il(il, arguments, quiet=quiet).stdout.strip()
        if returned != str(program.result): return f"returned {returned or 'nothing'}, expected {program.result}"
        if arguments.emu:
            elf = il.with_suffix(".elf")
            run_pepp(arguments.pepp_term, ["cc", *flags, "-o", elf, program.source], quiet)
            printed = run_executable(elf, arguments, quiet=quiet).stdout.strip()
            # The OS prints main's result unless it is 0.
            returned = printed.removeprefix("Main failed with return value ") or "0"
            if returned != str(program.result): return f"emu returned {returned}, expected {program.result}"
    except CommandFailed as error:
        return str(error)
    return None


def optional_passes(program, flags, arguments):
    """Returns cc's optional passes with the flags, in order. cc lists them on stderr."""
    listed = run_pepp(arguments.pepp_term, ["cc", *flags, "--pass-limit=0", "--print-pipeline-passes",
                                            program.source], quiet=True)
    return re.findall(r"^BISECT: NOT running pass \(\d+\) (\S+)$", listed.stderr, re.M)


def check_each_pass(program, level, out, arguments):
    """Checks the program with no optional passes, then with one more each time. Returns the first failure, prefixed by
    the last pass run, or None."""
    try:
        passes = optional_passes(program, [f"-O{level}", *arguments.cc_args], arguments)
    except CommandFailed as error:
        return str(error)
    if level and not passes: return "cc listed no passes"
    for count in range(len(passes) + 1):
        if failure := check_program(program, level, out, arguments, count):
            last = f"after {passes[count - 1]}" if count else "with no optional pass"
            return f"{last}: {failure}"
    return None


def check_programs(programs, arguments):
    failures = 0
    with tempfile.TemporaryDirectory() as scratch:
        out = KEEP.resolve() if arguments.keep else pathlib.Path(scratch)
        out.mkdir(exist_ok=True)
        check = check_each_pass if arguments.each_pass else check_program
        for program in programs:
            if program.skip and program.name not in arguments.programs: print(f"SKIP: {program.name}: {program.skip}")
            elif program.result is None: print(f"SKIP: {program.name}: check cannot run io fixtures yet")
            else:
                for level in arguments.levels or CHECKED_LEVELS:
                    failure = check(program, level, out, arguments)
                    if failure and not arguments.each_pass:
                        failure += f"\nTo find the pass, run: corpus.py check {program.name} -O {level} --each-pass"
                    print(f"{'FAIL' if failure else 'PASS'}: {program.name} -O{level}", *[failure] if failure else [],
                          sep="\n")
                    failures += failure is not None
    return 1 if failures else 0


def read_steps(ran):
    """Returns the step count printed by a run of ilemu or emu with --print-steps."""
    return int(re.search(r"^steps: (\d+)$", ran.stderr, re.M)[1])


def count_steps(il, arguments):
    """Returns the number of IL instructions and jumps executed by ilemu."""
    return read_steps(run_il(il, arguments, "--print-steps", quiet=True))


def count_text_bytes(obj, arguments):
    """Returns the size of the object file's .text section."""
    headers = run_pepp(arguments.pepp_term, ["readelf", "-S", obj], quiet=True).stdout
    # readelf prints the size after the type, address and offset.
    return int(re.search(r" \.text +\S+ +\S+ +\S+ +([0-9a-f]+) ", headers)[1], 16)


def count_code(program, scratch, flags, arguments):
    """Builds the program in the scratch directory, and returns the text_bytes and emu_steps counters of its Pep/10
    code."""
    obj, elf = pathlib.Path(scratch, "program.o"), pathlib.Path(scratch, "program.elf")
    run_pepp(arguments.pepp_term, ["cc", *flags, "-c", "-o", obj, program.source], quiet=True)
    run_pepp(arguments.pepp_term, ["cc", *flags, "-o", elf, obj], quiet=True)
    ran = run_executable(elf, arguments, "--print-steps", quiet=True)
    return {"text_bytes": count_text_bytes(obj, arguments), "emu_steps": read_steps(ran)}


def cc_flags(arguments):
    """Returns the -O flag, if any, followed by the arguments after `--`."""
    return [*([] if arguments.level is None else [f"-O{arguments.level}"]), *arguments.cc_args]


def count_program(program, arguments):
    """Returns the pass name and nonzero module counters of each run in il's pass log. Run 0 is the input. Also
    interprets the final IL, and stores the number of instructions and jumps executed in the last run's counters. With
    --emu, adds the counters of the Pep/10 code there. If the program fails to run, also returns the error."""
    flags = cc_flags(arguments)
    with tempfile.TemporaryDirectory() as scratch:
        source_il, il = pathlib.Path(scratch, "input.ssa"), pathlib.Path(scratch, "program.ssa")
        run_pepp(arguments.pepp_term, ["cc", *flags, "-O0", "--emit-il", source_il, program.source], quiet=True)
        ran = run_pepp(arguments.pepp_term,
                       ["il", f"-O{arguments.level or 0}", "--save-log=-", "-o", il, source_il], quiet=True)
        runs = [{"pass": run["pass"], "counters": {name: value for name, value in run["counters"].items() if value}}
                for run in json.loads(ran.stdout)["runs"]]
        try:
            runs[-1]["counters"]["steps"] = count_steps(il, arguments)
            if arguments.emu: runs[-1]["counters"] |= count_code(program, scratch, flags, arguments)
        except CommandFailed as error:
            return runs, error
    return runs, None


def count_after(program, pass_flags, arguments):
    """Returns the counters of the program compiled with the cc flags selecting its passes."""
    flags = [*cc_flags(arguments), *pass_flags]
    with tempfile.TemporaryDirectory() as scratch:
        il = pathlib.Path(scratch, "program.ssa")
        run_pepp(arguments.pepp_term, ["cc", *flags, "--emit-il", il, program.source], quiet=True)
        steps = {"steps": count_steps(il, arguments)}
        return steps | count_code(program, scratch, flags, arguments) if arguments.emu else steps


def print_rows(title, rows):
    """Prints a table with its first column aligned left and the others aligned right."""
    widths = [max(map(len, column)) for column in zip(*rows)]
    print(title)
    for name, *cells in rows:
        print(f"  {name.ljust(widths[0])}  {'  '.join(map(str.rjust, cells, widths[1:]))}".rstrip())


def print_table(title, runs):
    """Prints a counter in each row and a pass in each column."""
    names = dict.fromkeys(name for run in runs for name in run["counters"])
    print_rows(title, [["", *(run["pass"] for run in runs)],
                       *([name, *(str(run["counters"].get(name, "")) for run in runs)] for name in names)])


def harmonic_mean(counts):
    """Returns the harmonic mean of the ratios before / after, or None if every ratio is undefined or infinite. Takes
    pairs of counts, and leaves out those that start at zero."""
    inverse_ratios = [after / before for before, after in counts if before]
    return len(inverse_ratios) / sum(inverse_ratios) if any(inverse_ratios) else None


def format_mean(counts):
    """Returns the harmonic mean as a table cell, or an empty cell if it is undefined."""
    ratio = harmonic_mean(counts)
    return f"{ratio:.3f}x" if ratio else ""


def print_pass_means(counter, passes, tables, benchmarks):
    """Prints the harmonic means of the counter's before / after ratios at each pass. Takes the pass names of the first
    runs in each table, starting with "input", and the names of the benchmarks."""
    def mean(before, after, is_benchmark):
        return format_mean([(before[name], after[name]) for name in after if (name in benchmarks) == is_benchmark])

    counts = [{program: runs[index]["counters"][counter] for program, runs in tables.items()
               if counter in runs[index]["counters"] and counter in runs[0]["counters"]}
              for index in range(len(passes))]
    rows = [["", "vs previous", "vs no pass", "vs previous (benchmarks)", "vs no pass (benchmarks)"]]
    previous = counts[0]
    for name, after in zip(passes[1:], counts[1:]):
        if len(after) < len(counts[0]): rows.append([name, "", "", "", ""])
        else:
            rows.append([name, *(mean(before, after, is_benchmark) for is_benchmark in (False, True)
                                 for before in (previous, counts[0]))])
            previous = after
    print_rows(f"{counter}: harmonic mean of before / after", rows)


def print_left_out_means(counter, passes, tables, benchmarks):
    """Prints each left out pass's mean without / with ratios. Each table's last run must be the full build."""
    rows = [["", "without / with", "without / with (benchmarks)", "changed"]]
    for index, name in enumerate(passes):
        counts = {program: (runs[index]["counters"].get(counter), runs[-1]["counters"][counter])
                  for program, runs in tables.items() if counter in runs[-1]["counters"]}
        if any(without is None for without, _ in counts.values()): rows.append([name, "", "", ""])
        else:
            means = [format_mean([pair for program, pair in counts.items() if (program in benchmarks) == is_benchmark])
                     for is_benchmark in (False, True)]
            rows.append([name, *means, str(sum(without != full for without, full in counts.values()))])
    print_rows(f"{counter}: harmonic mean of without / with", rows)


def select_programs(programs, arguments):
    """Prints the reason for each skipped program, and returns the rest."""
    selected = []
    for program in programs:
        if program.skip and program.name not in arguments.programs: print(f"SKIP: {program.name}: {program.skip}")
        else: selected.append(program)
    return selected


def list_passes(program, arguments):
    """Returns cc's optional passes with the flags, which every program shares."""
    try:
        return optional_passes(program, cc_flags(arguments), arguments)
    except CommandFailed as error:
        sys.exit(f"corpus.py: {error}")


def count_tables(programs, passes, count_runs, build_flags, print_means, arguments):
    """Adds to the runs returned by count_runs the counters of one build for each entry of build_flags, in order. Prints
    the tables, the failed builds and the means, and saves the tables."""
    tables = {}
    failures = collections.defaultdict(list)
    pool = concurrent.futures.ThreadPoolExecutor(arguments.jobs)
    try:
        counting = [(program, pool.submit(count_runs, program, arguments),
                     [pool.submit(count_after, program, flags, arguments) for flags in build_flags])
                    for program in programs]
        for program, counted, counted_after in counting:
            try:
                runs, error = counted.result()
            except CommandFailed as error:
                print(f"SKIP: {program.name}: {error}")
                continue
            if error: print(f"{program.name}: cannot run: {error}")
            for index, counters in enumerate(counted_after):
                try:
                    runs[index]["counters"] |= counters.result()
                except CommandFailed as error:
                    # cc lists every optional pass before its error, so keep only the last line.
                    failures[index, str(error).splitlines()[-1]].append(program.name)
            tables[program.name] = runs
            print_table(program.name, runs)
    finally:
        # Drop the queued jobs if the user interrupts.
        pool.shutdown(cancel_futures=True)
    for (index, error), names in sorted(failures.items()):
        print(f"{passes[index]} (run {index}): {len(names)} failed (e.g., {names[0]}): {error}")
    if print_means:
        for counter in ["steps", *(["emu_steps", "text_bytes"] if arguments.emu else [])]:
            print_means(counter, tables=tables, benchmarks={p.name for p in programs if p.benchmark})
    if arguments.save: pathlib.Path(arguments.save).write_text(json.dumps(tables, indent=1) + "\n")
    return 0


def count_programs(programs, arguments):
    selected = select_programs(programs, arguments)
    passes = ["input", *list_passes(selected[0], arguments)] if arguments.each_pass else []
    build_flags = [[f"--pass-limit={limit}"] for limit in range(len(passes))]
    print_means = functools.partial(print_pass_means, passes=passes) if len(passes) > 1 else None
    return count_tables(selected, passes, count_program, build_flags, print_means, arguments)


def left_out_builds(passes, arguments):
    """Returns each build's left out pass and cc flags. The full build comes last, with "none" left out."""
    numbers = range(1, len(passes) + 1)
    builds = [(name, ["--opt-bisect=" + ",".join(str(other) for other in numbers if other != number)])
              for number, name in zip(numbers, passes)]
    if arguments.emu:
        builds += [(name, [f"--opt-disable={name}"]) for name in ("sink_addresses", "simpljmp", "place_blocks")]
    return [*builds, ("none", [])]


def count_without_each_pass(programs, arguments):
    selected = select_programs(programs, arguments)
    builds = left_out_builds(list_passes(selected[0], arguments), arguments)
    passes = [name for name, _ in builds]

    def blank_runs(program, arguments):
        return [{"pass": name, "counters": {}} for name in passes], None

    print_means = functools.partial(print_left_out_means, passes=passes[:-1])
    return count_tables(selected, passes, blank_runs, [flags for _, flags in builds], print_means, arguments)


def parse_arguments(argv):
    """Returns the parsed command line. The arguments after `--` become cc_args."""
    split = argv.index("--") if "--" in argv else len(argv)
    parser = argparse.ArgumentParser(prog="corpus.py", description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("list", help="print each program, and why any is skipped")
    common = argparse.ArgumentParser(add_help=False)
    common.add_argument("programs", nargs="*", metavar="PROGRAM", help="programs to compile (default: all)")
    common.add_argument("--pepp-term", default=os.environ.get("PEPP_TERM", "pepp-term"), help="pepp-term executable")
    common.add_argument("--emu", action="store_true", help="also run each program on the Pep/10 simulator")
    check = commands.add_parser("check", parents=[common], help="compile and run programs, and compare each result",
                                epilog="Arguments after -- go to cc.")
    check.add_argument("-O", dest="levels", type=int, choices=LEVELS, action="append",
                       help="repeatable optimization level (default: 0 and 1)")
    check.add_argument("--keep", action="store_true", help="write the IL and assembly to ./corpus/")
    check.add_argument("--each-pass", action="store_true",
                       help="report the first optional pass that makes a program fail")
    count = commands.add_parser("count", parents=[common],
                                help="print the IL counters after each pass and the final IL's step count",
                                epilog="Arguments after -- go to cc.")
    count.add_argument("-O", dest="level", type=int, choices=LEVELS, help="optimization level (default: 0)")
    modes = count.add_mutually_exclusive_group()
    modes.add_argument("--each-pass", action="store_true", help="also count after each optional pass")
    modes.add_argument("--without-each-pass", action="store_true",
                       help="leave out one optional pass at a time, and print the mean ratio of each pass")
    count.add_argument("-j", dest="jobs", type=int, metavar="N",
                       help="number of parallel jobs (default: from the number of CPUs)")
    count.add_argument("--save", metavar="FILE", help="also write the tables to FILE as JSON")
    arguments = parser.parse_args(argv[:split])
    arguments.cc_args = argv[split + 1:]
    # il runs the counted passes, and does not receive these arguments.
    pass_flags = ("-O", "--pass-limit", "--opt-bisect", "--opt-disable")
    if arguments.command == "count" and any(arg.startswith(pass_flags) for arg in arguments.cc_args):
        parser.error("pass -O before --, and select passes with --each-pass or --without-each-pass")
    return arguments


def main(argv):
    arguments = parse_arguments(argv)
    programs = read_manifest(MANIFEST)
    if arguments.command == "list":
        for program in programs: print(f"{program.name}: skipped, {program.skip}" if program.skip else program.name)
        return 0
    elif unknown := set(arguments.programs) - {program.name for program in programs}:
        sys.exit(f"corpus.py: not in the manifest: {', '.join(sorted(unknown))}")
    selected = [p for p in programs if not arguments.programs or p.name in arguments.programs]
    with tempfile.TemporaryDirectory() as scratch:
        out = KEEP.resolve() if arguments.command == "check" and arguments.keep else pathlib.Path(scratch)
        try:
            arguments.extra_modules = build_libc(out, arguments)
        except CommandFailed as error:
            sys.exit(f"corpus.py: {error}")
        if arguments.command == "check": return check_programs(selected, arguments)
        elif arguments.without_each_pass: return count_without_each_pass(selected, arguments)
        return count_programs(selected, arguments)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
