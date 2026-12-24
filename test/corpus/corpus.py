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
  corpus.py check collatz --keep          also write each program's IL to ./corpus/NAME.O<level>.ssa, and its Pep/10
                                          assembly to ./corpus/NAME.O<level>.pep
  corpus.py check collatz --emu           also run each program's assembly on the Pep/10 simulator
  corpus.py check --each-pass             add one optional pass at a time, and report the first that makes a
                                          program fail
  corpus.py count collatz -O 1            print collatz's IL counters after each pass, and its final IL's step count
  corpus.py count --save before.json      also save the counters to before.json, for compare_counts.py
  corpus.py count --emu                   also count the bytes of each program's Pep/10 code and the instructions it
                                          executes

check and count run the pepp-term given by --pepp-term, PEPP_TERM or PATH. In `scripts/fuzz shell`, PATH holds the fuzz
build's. Both run a skipped program only if it is named. Don't pass -c, -S or -o after --, since both choose cc's
outputs. If the backend rejects a program, --keep reports the error without failing the check. check passes -O for each
level it checks, and count only when given -O. check lets the stderr of cc and ilemu through to its own. --each-pass
limits cc with --pass-limit, which never skips legalization, and discards the stderr of each command that exits with 0.

--emu links each program with compiler-rt and runs it under the Pep/10 OS, so a failure that appears only there points
to a bug in the backend, the assembler or the linker. It needs make, and builds compiler-rt and the OS in a temporary
directory. To build them once, give a directory with --runtime. --keep then also writes each object file and executable
to ./corpus.

count also runs the final IL in ilemu, and lists the number of executed instructions and jumps as the steps counter of
the last pass. A compiler-rt call is one step. --emu adds two counters to the last pass: text_bytes is the size of the
program's code without compiler-rt, and emu_steps is the number of Pep/10 instructions executed, including those of
compiler-rt and the OS.

The exit code of check is 0 if every program that runs passes. count exits with 0 even if a command fails.
"""

import argparse
import dataclasses
import json
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

MANIFEST = pathlib.Path(__file__).resolve().parent / "manifest.json"
KEEP = pathlib.Path("corpus")
# The Makefile here builds compiler-rt, the OS and the linker script of a user program.
C_SAMPLES = pathlib.Path(__file__).resolve().parents[1] / "3rd" / "c_samples"
LEVELS = [0, 1, 2]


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


def write_assembly(program, level, asm, flags, arguments):
    """Compiles the program to Pep/10 assembly. Prints the error if the backend rejects the program."""
    # A failing cc leaves the previous file in place.
    asm.unlink(missing_ok=True)
    try:
        run_pepp(arguments.pepp_term, ["cc", *flags, "-S", "-o", asm, program.source], quiet=True)
    except CommandFailed as error:
        print(f"NOTE: {program.name} -O{level}: no assembly: {error}")


def build_runtime(scratch, arguments):
    """Builds compiler-rt, the OS and the linker script of a user program in --runtime's directory, or in a new
    subdirectory if it was not given. Stores the path in arguments.runtime."""
    arguments.runtime = (arguments.runtime or pathlib.Path(scratch) / "runtime").resolve()
    pepp_term = shutil.which(arguments.pepp_term)
    if not pepp_term: sys.exit(f"corpus.py: cannot run {arguments.pepp_term}")
    make = subprocess.run(["make", f"-j{os.cpu_count()}", "-C", C_SAMPLES, f"PEPP={pathlib.Path(pepp_term).resolve()}",
                           f"BUILD={arguments.runtime}", "runtime"], capture_output=True, text=True)
    if make.returncode != 0: sys.exit(f"corpus.py: cannot build the runtime:\n{make.stderr.rstrip()}")


def build_executable(program, asm, flags, arguments, quiet):
    """Compiles the program to the assembly file, assembles it and links it. Returns the paths of the object file and
    the executable, both beside asm."""
    obj, elf, runtime = asm.with_suffix(".o"), asm.with_suffix(".elf"), arguments.runtime
    run_pepp(arguments.pepp_term, ["cc", *flags, "-S", "-o", asm, program.source], quiet)
    # as warns about each name too long for its column in a listing.
    run_pepp(arguments.pepp_term, ["as", "-march", "pep10", asm, "-o", obj], quiet=True)
    run_pepp(arguments.pepp_term, ["ld", "-T", runtime / "user.ld", "-R", runtime / "os.elf", "-o", elf, obj,
                                   runtime / "librt.a"], quiet)
    return obj, elf


def run_executable(elf, arguments, *options, quiet):
    """Returns the completed emu run of the executable under the OS. The options go to emu."""
    return run_pepp(arguments.pepp_term, ["emu", "--system", "pep10", "--max-steps", 30_000_000, *options,
                                          arguments.runtime / "os.elf", elf, "--mmo", "charOut=-"], quiet)


def check_program(program, level, out, arguments, limit=None):
    """Compiles the program at the level into the output directory and interprets the IL. If --emu is given, also
    runs the assembly on the simulator. If limit is set, runs only that many optional passes and captures stderr.
    Returns the failure, or None if main returns the expected result."""
    il = out / f"{program.name}.O{level}.ssa"
    asm = il.with_suffix(".pep")
    quiet = limit is not None
    limits = [] if limit is None else [f"--pass-limit={limit}"]
    flags = [f"-O{level}", *limits, *arguments.cc_args]
    try:
        run_pepp(arguments.pepp_term, ["cc", *flags, "--emit-il", il, program.source], quiet)
        # cc writes neither output if one fails, so the assembly takes a second run.
        if arguments.keep: write_assembly(program, level, asm, flags, arguments)
        returned = run_pepp(arguments.pepp_term, ["ilemu", il], quiet).stdout.strip()
        if returned != str(program.result): return f"returned {returned or 'nothing'}, expected {program.result}"
        if arguments.emu:
            _, elf = build_executable(program, asm, flags, arguments, quiet)
            printed = run_executable(elf, arguments, quiet=quiet).stdout.strip()
            # The OS prints main's result unless it is 0.
            returned = printed.removeprefix("Main failed with return value ") or "0"
            if returned != str(program.result): return f"emu returned {returned}, expected {program.result}"
    except CommandFailed as error:
        return str(error)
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
        if arguments.emu: build_runtime(scratch, arguments)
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


def read_steps(ran):
    """Returns the step count printed by a run of ilemu or emu with --print-steps."""
    return int(re.search(r"^steps: (\d+)$", ran.stderr, re.M)[1])


def count_text_bytes(obj, arguments):
    """Returns the size of the object file's .text section."""
    headers = run_pepp(arguments.pepp_term, ["readelf", "-S", obj], quiet=True).stdout
    # readelf prints the size after the type, address and offset.
    return int(re.search(r" \.text +\S+ +\S+ +\S+ +([0-9a-f]+) ", headers)[1], 16)


def count_code(program, asm, flags, arguments):
    """Returns the text_bytes and emu_steps counters of the program's Pep/10 code."""
    obj, elf = build_executable(program, asm, flags, arguments, quiet=True)
    ran = run_executable(elf, arguments, "--print-steps", quiet=True)
    return {"text_bytes": count_text_bytes(obj, arguments), "emu_steps": read_steps(ran)}


def count_program(program, arguments):
    """Returns the pass name and nonzero module counters of each run in cc's pass log. Run 0 is the input. Also
    interprets the final IL, and stores the number of instructions and jumps executed in the last run's counters. With
    --emu, adds the counters of the Pep/10 code there. If a program fails to run, prints the error and returns the
    other counters."""
    flags = [*([] if arguments.level is None else [f"-O{arguments.level}"]), *arguments.cc_args]
    with tempfile.TemporaryDirectory() as scratch:
        il = pathlib.Path(scratch) / f"{program.name}.ssa"
        ran = run_pepp(arguments.pepp_term,
                       ["cc", *flags, "--save-log=-", "--emit-il", il, program.source], quiet=True)
        runs = [{"pass": run["pass"], "counters": {name: value for name, value in run["counters"].items() if value}}
                for run in json.loads(ran.stdout)["runs"]]
        try:
            runs[-1]["counters"]["steps"] = read_steps(
                run_pepp(arguments.pepp_term, ["ilemu", "--print-steps", il], quiet=True))
            if arguments.emu: runs[-1]["counters"] |= count_code(program, il.with_suffix(".pep"), flags, arguments)
        except CommandFailed as error:
            print(f"{program.name}: cannot run: {error}")
    return runs


def print_table(title, runs):
    """Prints a counter in each row and a pass in each column."""
    names = dict.fromkeys(name for run in runs for name in run["counters"])
    rows = [["", *(run["pass"] for run in runs)],
            *([name, *(str(run["counters"].get(name, "")) for run in runs)] for name in names)]
    widths = [max(map(len, column)) for column in zip(*rows)]
    print(title)
    for name, *cells in rows: print(f"  {name.ljust(widths[0])}  {'  '.join(map(str.rjust, cells, widths[1:]))}")


def count_programs(programs, arguments):
    tables = {}
    with tempfile.TemporaryDirectory() as scratch:
        if arguments.emu: build_runtime(scratch, arguments)
        for program in programs:
            if program.skip and program.name not in arguments.programs: print(f"SKIP: {program.name}: {program.skip}")
            else:
                try:
                    tables[program.name] = count_program(program, arguments)
                    print_table(program.name, tables[program.name])
                except CommandFailed as error:
                    print(f"SKIP: {program.name}: {error}")
    if arguments.save: pathlib.Path(arguments.save).write_text(json.dumps(tables, indent=1) + "\n")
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
    common.add_argument("--emu", action="store_true", help="also run the assembly on the Pep/10 simulator")
    common.add_argument("--runtime", type=pathlib.Path, metavar="DIR",
                        help="directory where --emu builds compiler-rt and the OS (default: a temporary directory)")
    check = commands.add_parser("check", parents=[common], help="compile and run programs, and compare each result",
                                epilog="Arguments after -- go to cc.")
    check.add_argument("-O", dest="levels", type=int, choices=LEVELS, action="append",
                       help="repeatable optimization level (default: 0, 1 and 2)")
    check.add_argument("--keep", action="store_true", help="write the IL and assembly to ./corpus/")
    check.add_argument("--each-pass", action="store_true",
                       help="report the first optional pass that makes a program fail")
    count = commands.add_parser("count", parents=[common],
                                help="print the IL counters after each pass and the final IL's step count",
                                epilog="Arguments after -- go to cc (e.g., --passes=LIST in place of -O).")
    count.add_argument("-O", dest="level", type=int, choices=LEVELS, help="optimization level (default: cc's)")
    count.add_argument("--save", metavar="FILE", help="also write the tables to FILE as JSON")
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
