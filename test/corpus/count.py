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
  python3 test/corpus count --emu                  also count the bytes of each program's Pep/10 code, the
                                                   instructions it executes and the stack it uses
  python3 test/corpus count --emu --each-pass      also count after each optional pass, and print the mean ratio of each
                                                   pass
  python3 test/corpus count -O 1 --codegen-passes  also count after the code generation passes
  python3 test/corpus count -O 1 --without-each-pass
                                                   leave out one pass at a time, and print how each changes the counters

count runs the optimization passes in tac, which logs the counters. Except with --codegen-passes, count also runs the
final IL in tacemu, and lists the number of executed instructions and jumps, including those of the C library, as the
steps counter of the last pass. A multiplication or division is one step, since tac does not legalize the IL. --emu adds
the counters text_bytes, emu_steps and stack_usage to the last pass. text_bytes is the size of the program's code
without compiler-rt and the C library, and emu_steps is the number of Pep/10 instructions executed, including those of
compiler-rt, the C library and the OS. stack_usage is the maximum number of stack bytes used by the user program, not
counting those of the OS. --emu also counts the instructions in the program's code by addressing mode (e.g., mode_sfx),
but prints no means of these counters. Without -O, count passes none to cc.

--each-pass also adds steps, and with --emu text_bytes, emu_steps and stack_usage, to the input and to each optional
pass. It measures a build that runs the optional passes up to that one, then gcm or ssa if needed to restore SSA form.
For text_bytes, emu_steps and stack_usage, the build then runs the required passes. Each of these counters gets a table
at the end, which compares each pass with the previous pass and with no optional pass. It shows the harmonic mean of the
programs' before / after ratios, which exceeds 1 if the counter fell. Benchmarks have their own means. If any program
fails with the passes up to some pass, that pass has no means, and those of the next pass include its effect. Programs
that fail with no optional pass are left out.

--without-each-pass builds each program once without each optional pass, and once with all of them. With --emu, it also
leaves out sink_addresses, simpljmp and place_blocks. For each counter it prints the harmonic mean of the programs'
without / with ratios, which exceeds 1 if the pass lowers the counter, and counts the programs that change. cc fails
without ssa or the first gcm, so neither has means. Leaving out the last gcm changes nothing, since cc appends gcm to
restore SSA form. --save writes a run for each pass left out, then the full build. The compare subcommand reads that
last run.

--codegen-passes has tac run all of cc's passes for Pep/10, adding those from strength_reduction to place_blocks. count
then lists no steps, since expand_libcalls replaces multiplications with calls.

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
from tables import counts_by_run, each_pass_pairs, harmonic_mean, left_out_pairs, print_rows
from term import LEVELS, CommandFailed, build_libc, optional_passes, pipeline_passes, run_executable, run_il, run_pepp

ADDRESSING_MODES = ["unary", "i", "d", "n", "s", "sf", "x", "sx", "sfx"]


def read_count(ran, label):
    """Returns the number printed after the label on stderr by a run of tacemu or emu."""
    return int(re.search(rf"^{label}: (\d+)$", ran.stderr, re.M)[1])


def count_steps(il, arguments):
    """Returns the number of IL instructions and jumps executed by tacemu."""
    return read_count(run_il(il, arguments, "--print-steps", quiet=True), "steps")


def count_text_bytes(obj, arguments):
    """Returns the size of the object file's .text section."""
    headers = run_pepp(arguments.pepp_term, ["readelf", "-S", obj], quiet=True).stdout
    # readelf prints the size after the type, address and offset.
    return int(re.search(r" \.text +\S+ +\S+ +\S+ +([0-9a-f]+) ", headers)[1], 16)


def count_addressing_modes(program, flags, arguments):
    """Returns the number of instructions of each addressing mode in the program's Pep/10 code."""
    assembly = run_pepp(arguments.pepp_term, ["cc", *flags, "-S", "-o", "-", program.source], quiet=True).stdout
    counts = dict.fromkeys(ADDRESSING_MODES, 0)
    for operand, mode in re.findall(r"^ +[A-Z]+(?: +([^\s,;]+)(?:,(\w+))?)?", assembly, re.M):
        # cc -S omits the mode of an immediate branch.
        counts[mode or ("i" if operand else "unary")] += 1
    return {f"mode_{mode}": count for mode, count in counts.items()}


def count_code(program, scratch, flags, arguments):
    """Returns the text_bytes, emu_steps, stack_usage and addressing mode counters of the program's Pep/10 code."""
    obj, elf = pathlib.Path(scratch, "program.o"), pathlib.Path(scratch, "program.elf")
    run_pepp(arguments.pepp_term, ["cc", *flags, "--verify-each", "-c", "-o", obj, program.source], quiet=True)
    run_pepp(arguments.pepp_term, ["cc", *flags, "-o", elf, obj], quiet=True)
    ran = run_executable(elf, arguments, "--print-steps", "--print-stack-usage", quiet=True)
    return {"text_bytes": count_text_bytes(obj, arguments), "emu_steps": read_count(ran, "steps"),
            "stack_usage": read_count(ran, "stack usage"), **count_addressing_modes(program, flags, arguments)}


def cc_flags(arguments):
    """Returns the -O flag, if any, followed by the arguments after `--`."""
    return [*([] if arguments.level is None else [f"-O{arguments.level}"]), *arguments.cc_args]


def count_passes(program, il, selection, arguments):
    """Writes the final IL to the given path, and returns the counters of each pass run. Run 0 is the input."""
    source_il = il.with_name("input.pept")
    run_pepp(arguments.pepp_term, ["cc", *cc_flags(arguments), "-O0", "--emit-tac", source_il, program.source],
             quiet=True)
    ran = run_pepp(arguments.pepp_term, ["tac", selection, "--verify-each", "--save-log=-", "-o", il, source_il],
                   quiet=True)
    return [{"pass": run["pass"], "counters": {name: value for name, value in run["counters"].items() if value}}
            for run in json.loads(ran.stdout)["runs"]]


def count_program(program, arguments):
    """Returns the counters of each pass run at the -O level, and the error from running the program, or None."""
    with tempfile.TemporaryDirectory() as scratch:
        il = pathlib.Path(scratch, "program.pept")
        runs = count_passes(program, il, f"-O{arguments.level or 0}", arguments)
        try:
            runs[-1]["counters"]["steps"] = count_steps(il, arguments)
            if arguments.emu: runs[-1]["counters"] |= count_code(program, scratch, cc_flags(arguments), arguments)
        except CommandFailed as error:
            return runs, error
    return runs, None


def count_after(program, pass_flags, arguments):
    """Returns the counters of the program compiled with the cc flags selecting its passes."""
    flags = [*cc_flags(arguments), *pass_flags]
    with tempfile.TemporaryDirectory() as scratch:
        il = pathlib.Path(scratch, "program.pept")
        run_pepp(arguments.pepp_term, ["cc", *flags, "--verify-each", "--emit-tac", il, program.source], quiet=True)
        steps = {"steps": count_steps(il, arguments)}
        return steps | count_code(program, scratch, flags, arguments) if arguments.emu else steps


def print_table(title, runs):
    """Prints a counter in each row and a pass in each column."""
    names = dict.fromkeys(name for run in runs for name in run["counters"])
    print_rows(title, [["", *(run["pass"] for run in runs)],
                       *([name, *(str(run["counters"].get(name, "")) for run in runs)] for name in names)])


def mean_cell(pairs, benchmarks, is_benchmark):
    """Returns the harmonic mean over the benchmarks, or over the other programs, or an empty cell if undefined."""
    ratio = harmonic_mean([pair for program, pair in pairs.items() if (program in benchmarks) == is_benchmark])
    return f"{ratio:.3f}x" if ratio else ""


def print_pass_means(counter, passes, tables, benchmarks):
    """Prints the harmonic means of the counter's before / after ratios at each pass. Takes the pass names of the first
    runs in each table, starting with "input", and the names of the benchmarks."""
    counts = counts_by_run(counter, len(passes), tables)
    rows = [["", "vs previous", "vs no pass", "vs previous (benchmarks)", "vs no pass (benchmarks)"]]
    for name, pairs in zip(passes[1:], each_pass_pairs(counts)):
        if pairs is None: rows.append([name, "", "", "", ""])
        else:
            vs_no_pass = {program: (counts[0][program], after) for program, (_, after) in pairs.items()}
            rows.append([name, *(mean_cell(versus, benchmarks, is_benchmark) for is_benchmark in (False, True)
                                 for versus in (pairs, vs_no_pass))])
    print_rows(f"{counter}: harmonic mean of before / after", rows)


def print_left_out_means(counter, passes, tables, benchmarks):
    """Prints each left out pass's mean without / with ratios."""
    rows = [["", "without / with", "without / with (benchmarks)", "changed"]]
    for index, name in enumerate(passes):
        counts = left_out_pairs(counter, index, tables)
        if counts is None: rows.append([name, "", "", ""])
        else:
            means = [mean_cell(counts, benchmarks, is_benchmark) for is_benchmark in (False, True)]
            rows.append([name, *means, str(sum(without != full for without, full in counts.values()))])
    print_rows(f"{counter}: harmonic mean of without / with", rows)


def select_programs(programs, arguments):
    """Prints the reason for each skipped program, and returns the rest."""
    selected = []
    for program in programs:
        if program.skip and program.name not in arguments.programs: print(f"SKIP: {program.name}: {program.skip}")
        else: selected.append(program)
    return selected


def list_passes(read_passes, program, arguments):
    """Returns one of cc's pass lists for the flags, or exits. The list is the same for every program."""
    try:
        return read_passes(program, cc_flags(arguments), arguments)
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


def print_failures(failures, descriptions):
    """Prints the number of programs failing each build with each error, and one of them."""
    for (index, error), names in sorted(failures.items()):
        print(f"{descriptions[index]}: {len(names)} failed (e.g., {names[0]}): {error}")


def count_builds(programs, descriptions, count_runs, build_flags, arguments):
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
    print_failures(failures, descriptions)
    return tables


def mean_counters(arguments):
    """Returns the names of the counters that get means."""
    return ["steps", *(["emu_steps", "text_bytes", "stack_usage"] if arguments.emu else [])]


def count_programs(programs, arguments):
    """Prints the counters, plus the means under --each-pass, and returns the tables."""
    passes = ["input", *list_passes(optional_passes, programs[0], arguments)] if arguments.each_pass else []
    build_flags = [[f"--opt-bisect=0-{limit}"] for limit in range(len(passes))]
    descriptions = [f"up to {name} (pass {limit})" if limit else "with no optional pass"
                    for limit, name in enumerate(passes)]
    tables = count_builds(programs, descriptions, count_program, build_flags, arguments)
    if len(passes) > 1:
        for counter in mean_counters(arguments):
            print_pass_means(counter, passes, tables, benchmark_names(programs))
    return tables


def left_out_builds(passes, arguments):
    """Returns each build's name, description and cc flags. The full build comes last, with the name "none"."""
    numbers = range(1, len(passes) + 1)
    builds = [(name, f"without {name} (pass {number})",
               ["--opt-bisect=" + ",".join(str(other) for other in numbers if other != number)])
              for number, name in zip(numbers, passes)]
    if arguments.emu:
        builds += [(name, f"without {name}", [f"--opt-disable={name}"])
                   for name in ("sink_addresses", "simpljmp", "place_blocks")]
    return [*builds, ("none", "with every pass", [])]


def count_without_each_pass(programs, arguments):
    """Prints the counters and means with one pass left out at a time, and returns the tables."""
    builds = left_out_builds(list_passes(optional_passes, programs[0], arguments), arguments)
    passes, descriptions, build_flags = map(list, zip(*builds))

    def blank_runs(program, arguments):
        return [{"pass": name, "counters": {}} for name in passes], None

    tables = count_builds(programs, descriptions, blank_runs, build_flags, arguments)
    for counter in mean_counters(arguments):
        print_left_out_means(counter, passes[:-1], tables, benchmark_names(programs))
    return tables


def count_codegen_passes(programs, arguments):
    """Prints the counters after each pass run by cc, and returns the tables."""
    selection = "--passes=" + list_passes(pipeline_passes, programs[0], arguments)

    def codegen_runs(program, arguments):
        with tempfile.TemporaryDirectory() as scratch:
            runs = count_passes(program, pathlib.Path(scratch, "program.pept"), selection, arguments)
            try:
                if arguments.emu: runs[-1]["counters"] |= count_code(program, scratch, cc_flags(arguments), arguments)
            except CommandFailed as error:
                return runs, error
        return runs, None

    return count_builds(programs, [], codegen_runs, [], arguments)


def run_count(arguments):
    # tac runs the counted passes, and does not receive these arguments.
    pass_flags = ("-O", "--opt-bisect", "--opt-disable")
    if any(arg.startswith(pass_flags) for arg in arguments.cc_args):
        arguments.error("pass -O before --, and select passes with --each-pass or --without-each-pass")
    programs = find_programs(arguments.programs)
    with tempfile.TemporaryDirectory() as scratch:
        arguments.extra_modules = build_libc(pathlib.Path(scratch), arguments)
        if arguments.without_each_pass: count_mode = count_without_each_pass
        elif arguments.codegen_passes: count_mode = count_codegen_passes
        else: count_mode = count_programs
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
    modes.add_argument("--codegen-passes", action="store_true",
                       help="count after every pass run by cc for Pep/10, and omit steps")
    parser.add_argument("-j", dest="jobs", type=int, metavar="N",
                        help="number of parallel jobs (default: from the number of CPUs)")
    parser.add_argument("--save", metavar="FILE", help="also write the tables to FILE as JSON")
    parser.set_defaults(run=run_count, error=parser.error)
