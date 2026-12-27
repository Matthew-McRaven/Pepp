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

"""Print each program's IL counters after each pass and the step count of its final IL.

  python3 test/corpus count collatz -O 1           count one program
  python3 test/corpus count --save before.json     also save the counters to before.json, for the compare subcommand
  python3 test/corpus count --emu                  also count the bytes of each program's Pep/10 code and the
                                                   instructions it executes
  python3 test/corpus count --emu --each-pass      also count after each optional pass, and print the mean ratio of each
                                                   pass
  python3 test/corpus count -O 1 --without-each-pass
                                                   leave out one pass at a time, and print how each changes the counters

count runs the optimization passes in il, which logs the counters. count also runs the final IL in ilemu, and lists the
number of executed instructions and jumps, including those of the C library, as the steps counter of the last pass. A
multiplication or division is one step, since il does not legalize the IL. --emu adds the counters text_bytes and
emu_steps to the last pass. text_bytes is the size of the program's code without compiler-rt and the C library, and
emu_steps is the number of Pep/10 instructions executed, including those of compiler-rt, the C library and the OS.
Without -O, count passes none to cc.

--each-pass also adds steps, and with --emu text_bytes and emu_steps, to the input and to each optional pass. It
measures a build that runs the optional passes up to that one, then gcm or ssa if needed to restore SSA form. For
text_bytes and emu_steps, the build then runs the required passes. Each of these counters gets a table at the end, which
compares each pass with the previous pass and with no optional pass. It shows the harmonic mean of the programs' before
/ after ratios, which exceeds 1 if the counter fell. Benchmarks have their own means. If any program fails with the
passes up to some pass, that pass has no means, and those of the next pass include its effect. Programs that fail with
no optional pass are left out.

--without-each-pass builds each program once without each optional pass, and once with all of them. With --emu, it also
leaves out sink_addresses, simpljmp and place_blocks. For each counter it prints the harmonic mean of the programs'
without / with ratios, which exceeds 1 if the pass lowers the counter, and counts the programs that change. cc fails
without ssa or the first gcm, so neither has means. Leaving out the last gcm changes nothing, since cc appends gcm to
restore SSA form. --save writes a run for each pass left out, then the full build. The compare subcommand reads that
last run.

The exit code is 0 even if a program fails to compile or run.
"""

import argparse
import collections
import concurrent.futures
import json
import pathlib
import re
import sys
import tempfile

from manifest import benchmark_names, find_programs
from tables import harmonic_mean, print_rows
from term import LEVELS, CommandFailed, build_libc, optional_passes, run_executable, run_il, run_pepp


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


def print_table(title, runs):
    """Prints a counter in each row and a pass in each column."""
    names = dict.fromkeys(name for run in runs for name in run["counters"])
    print_rows(title, [["", *(run["pass"] for run in runs)],
                       *([name, *(str(run["counters"].get(name, "")) for run in runs)] for name in names)])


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
        sys.exit(f"corpus: {error}")


def merge_counters(name, runs, builds, failures):
    """Adds the counters of build N to run N of a program. Lists the program under each of its failed builds."""
    for index, build in enumerate(builds):
        try:
            runs[index]["counters"] |= build.result()
        except CommandFailed as error:
            # cc lists every optional pass before its error, so keep only the last line.
            failures[index, str(error).splitlines()[-1]].append(name)


def print_failures(failures, passes):
    """Prints the number of programs failing each build with each error, and one of them."""
    for (index, error), names in sorted(failures.items()):
        print(f"{passes[index]} (run {index}): {len(names)} failed (e.g., {names[0]}): {error}")


def count_builds(programs, passes, count_runs, build_flags, arguments):
    """Returns each program's runs, adding build N's counters to run N. Prints the tables and the failed builds."""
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
            merge_counters(program.name, runs, counted_after, failures)
            tables[program.name] = runs
            print_table(program.name, runs)
    finally:
        # Drop the queued jobs if the user interrupts.
        pool.shutdown(cancel_futures=True)
    print_failures(failures, passes)
    return tables


def mean_counters(arguments):
    """Returns the names of the counters that get means."""
    return ["steps", *(["emu_steps", "text_bytes"] if arguments.emu else [])]


def count_programs(programs, arguments):
    """Prints the counters, plus the means under --each-pass, and returns the tables."""
    passes = ["input", *list_passes(programs[0], arguments)] if arguments.each_pass else []
    build_flags = [[f"--pass-limit={limit}"] for limit in range(len(passes))]
    tables = count_builds(programs, passes, count_program, build_flags, arguments)
    if len(passes) > 1:
        for counter in mean_counters(arguments):
            print_pass_means(counter, passes, tables, benchmark_names(programs))
    return tables


def left_out_builds(passes, arguments):
    """Returns each build's left out pass and cc flags. The full build comes last, with "none" left out."""
    numbers = range(1, len(passes) + 1)
    builds = [(name, ["--opt-bisect=" + ",".join(str(other) for other in numbers if other != number)])
              for number, name in zip(numbers, passes)]
    if arguments.emu:
        builds += [(name, [f"--opt-disable={name}"]) for name in ("sink_addresses", "simpljmp", "place_blocks")]
    return [*builds, ("none", [])]


def count_without_each_pass(programs, arguments):
    """Prints the counters and means with one pass left out at a time, and returns the tables."""
    builds = left_out_builds(list_passes(programs[0], arguments), arguments)
    passes = [name for name, _ in builds]

    def blank_runs(program, arguments):
        return [{"pass": name, "counters": {}} for name in passes], None

    tables = count_builds(programs, passes, blank_runs, [flags for _, flags in builds], arguments)
    for counter in mean_counters(arguments):
        print_left_out_means(counter, passes[:-1], tables, benchmark_names(programs))
    return tables


def run_count(arguments):
    # il runs the counted passes, and does not receive these arguments.
    pass_flags = ("-O", "--pass-limit", "--opt-bisect", "--opt-disable")
    if any(arg.startswith(pass_flags) for arg in arguments.cc_args):
        arguments.error("pass -O before --, and select passes with --each-pass or --without-each-pass")
    programs = find_programs(arguments.programs)
    with tempfile.TemporaryDirectory() as scratch:
        arguments.extra_modules = build_libc(pathlib.Path(scratch), arguments)
        count_mode = count_without_each_pass if arguments.without_each_pass else count_programs
        tables = count_mode(select_programs(programs, arguments), arguments)
    if arguments.save: pathlib.Path(arguments.save).write_text(json.dumps(tables, indent=1) + "\n")
    return 0


def add_parser(commands, common):
    parser = commands.add_parser("count", parents=[common],
                                 help="print the IL counters after each pass and the final IL's step count",
                                 description=__doc__, epilog=common.epilog,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("-O", dest="level", type=int, choices=LEVELS, help="optimization level (default: 0)")
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument("--each-pass", action="store_true", help="also count after each optional pass")
    modes.add_argument("--without-each-pass", action="store_true",
                       help="leave out one optional pass at a time, and print the mean ratio of each pass")
    parser.add_argument("-j", dest="jobs", type=int, metavar="N",
                        help="number of parallel jobs (default: from the number of CPUs)")
    parser.add_argument("--save", metavar="FILE", help="also write the tables to FILE as JSON")
    parser.set_defaults(run=run_count, error=parser.error)
