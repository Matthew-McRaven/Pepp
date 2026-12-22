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
  corpus.py check matrix -O 0             check one program at one level (default: every program at 0, 1 and 2)
  corpus.py check collatz -O 1 -- --print-changed --side-by-side
                                          pass the flags after -- to cc
  corpus.py check collatz --keep          also write each program's IL to ./corpus/NAME.O<level>.ssa
  corpus.py check --each-pass             add one optional pass at a time, and report the first that makes a
                                          program fail
  corpus.py count collatz -O 1            print collatz's IL counters after each pass
  corpus.py count --save before.json      also save the counters to before.json
  corpus.py count --compare before.json   also print each counter that changed since before.json, then the changes in
                                          the last pass's counters summed over the programs. before.json may come
                                          from another level or other cc flags.

check and count run the pepp-term given by --pepp-term, PEPP_TERM or PATH. In `scripts/fuzz shell`, PATH holds the
fuzz build's. Both run a skipped program only if it is named. check passes -O and -o to cc, and lets the stderr of cc
and ilemu through to its own. --each-pass limits cc with --pass-limit, which never skips legalization, and discards the
stderr of each command that exits with 0.

The exit code of check is 0 if every program that runs passes. count exits with 0 even if cc fails.
"""

import argparse
import collections
import dataclasses
import json
import os
import pathlib
import re
import subprocess
import sys
import tempfile

MANIFEST = pathlib.Path(__file__).resolve().parent / "manifest.json"
KEEP = pathlib.Path("corpus")
LEVELS = [0, 1, 2]


@dataclasses.dataclass
class Program:
    name: str
    source: pathlib.Path
    # main's result, or None for a program with only io fixtures.
    result: int | None
    # Why harnesses skip the program, or None.
    skip: str | None


def read_manifest(path):
    """Returns the manifest's programs. Paths in the manifest are relative to its directory."""
    data = json.loads(path.read_text())
    if data["version"] != 1: sys.exit(f"corpus.py: {path}: unsupported version {data['version']}")
    return [Program(name=entry["name"], source=path.parent / entry["source"], result=entry.get("result"),
                    skip=entry.get("skip")) for entry in data["programs"]]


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


def check_program(program, level, out, arguments, limit=None):
    """Compiles the program at the level into the output directory and interprets the IL. If limit is set, runs only
    that many optional passes and captures stderr. Returns the failure, or None if main returns the expected result."""
    il = out / f"{program.name}.O{level}.ssa"
    quiet = limit is not None
    limits = [] if limit is None else [f"--pass-limit={limit}"]
    try:
        run_pepp(arguments.pepp_term, ["cc", f"-O{level}", *limits, *arguments.cc_args, "-o", il, program.source],
                 quiet)
        returned = run_pepp(arguments.pepp_term, ["ilemu", il], quiet).stdout.strip()
    except CommandFailed as error:
        return str(error)
    if returned != str(program.result): return f"returned {returned or 'nothing'}, expected {program.result}"
    return None


def optional_passes(program, level, arguments):
    """Returns cc's optional passes at the level, in order. cc lists them on stderr."""
    listed = run_pepp(arguments.pepp_term, ["cc", f"-O{level}", "--pass-limit=0", "--print-pipeline-passes",
                                            program.source], quiet=True)
    return re.findall(r"^BISECT: NOT running pass \(\d+\) (\S+)$", listed.stderr, re.M)


def check_each_pass(program, level, out, arguments):
    """Checks the program with no optional passes, then with one more each time. Returns the first failure, prefixed by
    the last pass run, or None."""
    try:
        passes = optional_passes(program, level, arguments)
    except CommandFailed as error:
        return str(error)
    if not passes: return "cc listed no passes"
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
                for level in arguments.levels or LEVELS:
                    failure = check(program, level, out, arguments)
                    if failure and not arguments.each_pass:
                        failure += f"\nTo find the pass, run: corpus.py check {program.name} -O {level} --each-pass"
                    print(f"{'FAIL' if failure else 'PASS'}: {program.name} -O{level}", *[failure] if failure else [],
                          sep="\n")
                    failures += failure is not None
    return 1 if failures else 0


def count_program(program, arguments):
    """Returns the pass name and nonzero module counters of each run in cc's pass log. Run 0 is the input."""
    levels = [] if arguments.level is None else [f"-O{arguments.level}"]
    ran = run_pepp(arguments.pepp_term, ["cc", *levels, *arguments.cc_args, "--save-log=-", program.source], quiet=True)
    return [{"pass": run["pass"], "counters": {name: value for name, value in run["counters"].items() if value}}
            for run in json.loads(ran.stdout)["runs"]]


def print_table(title, runs):
    """Prints a counter in each row and a pass in each column."""
    names = dict.fromkeys(name for run in runs for name in run["counters"])
    rows = [["", *(run["pass"] for run in runs)],
            *([name, *(str(run["counters"].get(name, "")) for run in runs)] for name in names)]
    widths = [max(map(len, column)) for column in zip(*rows)]
    print(title)
    for name, *cells in rows: print(f"  {name.ljust(widths[0])}  {'  '.join(map(str.rjust, cells, widths[1:]))}")


def print_changes(title, old, new):
    """Prints each counter that differs between the mappings. Treats a missing counter as 0."""
    for name in dict.fromkeys([*old, *new]):
        before, after = old.get(name, 0), new.get(name, 0)
        if before != after: print(f"{title}: {name}: {before} -> {after} ({after - before:+})")


def last_pass_total(tables, programs):
    """Returns the last pass's counters, summed over the listed programs."""
    total = collections.Counter()
    for name in programs: total.update(tables[name][-1]["counters"])
    return total


def compare_tables(before, after):
    """Prints the counters that changed for each program in both sets of tables, then the changes in the last pass's
    counters summed over those programs. If a program's passes differ, compares only the last pass."""
    shared = [name for name in after if name in before]
    for name in shared:
        old, new = before[name], after[name]
        if [run["pass"] for run in old] == [run["pass"] for run in new]:
            for index, (old_run, new_run) in enumerate(zip(old, new)):
                print_changes(f"{name}: run {index} ({old_run['pass']})", old_run["counters"], new_run["counters"])
        else: print_changes(f"{name}: last pass", old[-1]["counters"], new[-1]["counters"])
    print_changes(f"total of {len(shared)} programs", last_pass_total(before, shared), last_pass_total(after, shared))


def count_programs(programs, arguments):
    before = json.loads(pathlib.Path(arguments.compare).read_text()) if arguments.compare else None
    tables = {}
    for program in programs:
        if program.skip and program.name not in arguments.programs: print(f"SKIP: {program.name}: {program.skip}")
        else:
            try:
                tables[program.name] = count_program(program, arguments)
                print_table(program.name, tables[program.name])
            except CommandFailed as error:
                print(f"SKIP: {program.name}: {error}")
    if arguments.save: pathlib.Path(arguments.save).write_text(json.dumps(tables, indent=1) + "\n")
    if before is not None: compare_tables(before, tables)
    return 0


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
    check = commands.add_parser("check", parents=[common], help="compile and run programs, and compare each result",
                                epilog="Arguments after -- go to cc.")
    check.add_argument("-O", dest="levels", type=int, choices=LEVELS, action="append",
                       help="repeatable optimization level (default: 0, 1 and 2)")
    check.add_argument("--keep", action="store_true", help="write the IL to ./corpus/")
    check.add_argument("--each-pass", action="store_true",
                       help="report the first optional pass that makes a program fail")
    count = commands.add_parser("count", parents=[common], help="print the IL counters after each pass",
                                epilog="Arguments after -- go to cc (e.g., --passes=LIST in place of -O).")
    count.add_argument("-O", dest="level", type=int, choices=LEVELS, help="optimization level (default: cc's)")
    count.add_argument("--save", metavar="FILE", help="also write the tables to FILE as JSON")
    count.add_argument("--compare", metavar="FILE", help="also print each change from the tables saved in FILE")
    arguments = parser.parse_args(argv[:split])
    arguments.cc_args = argv[split + 1:]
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
    return (check_programs if arguments.command == "check" else count_programs)(selected, arguments)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
