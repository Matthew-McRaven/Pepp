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

check runs the pepp-term given by --pepp-term, PEPP_TERM or PATH. In `scripts/fuzz shell`, PATH holds the fuzz
build's. check runs a skipped program only if it is named. check passes -O and -o to cc, and lets the stderr of cc and
ilemu through to its own.

The exit code is 0 if every program that runs passes.
"""

import argparse
import dataclasses
import json
import os
import pathlib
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


def run_pepp(pepp_term, arguments):
    """Runs pepp-term and returns its stdout, or raises CommandFailed."""
    sys.stdout.flush()
    try:
        ran = subprocess.run([pepp_term, *map(str, arguments)], stdout=subprocess.PIPE, text=True, timeout=60)
    except subprocess.TimeoutExpired:
        raise CommandFailed(f"{arguments[0]} timed out")
    if ran.returncode != 0: raise CommandFailed(f"{arguments[0]} exited with {ran.returncode}")
    return ran.stdout


def check_program(program, level, out, arguments):
    """Compiles the program at the level into the output directory and interprets the IL. Returns the failure, or None
    if main returns the expected result."""
    il = out / f"{program.name}.O{level}.ssa"
    try:
        run_pepp(arguments.pepp_term, ["cc", f"-O{level}", *arguments.cc_args, "-o", il, program.source])
        returned = run_pepp(arguments.pepp_term, ["ilemu", il]).strip()
    except CommandFailed as error:
        return str(error)
    if returned != str(program.result): return f"returned {returned or 'nothing'}, expected {program.result}"
    return None


def check_programs(programs, arguments):
    failures = 0
    with tempfile.TemporaryDirectory() as scratch:
        out = KEEP.resolve() if arguments.keep else pathlib.Path(scratch)
        out.mkdir(exist_ok=True)
        for program in programs:
            if program.skip and program.name not in arguments.programs: print(f"SKIP: {program.name}: {program.skip}")
            elif program.result is None: print(f"SKIP: {program.name}: check cannot run io fixtures yet")
            else:
                for level in arguments.levels or LEVELS:
                    failure = check_program(program, level, out, arguments)
                    print(f"{'FAIL' if failure else 'PASS'}: {program.name} -O{level}", *[failure] if failure else [],
                          sep="\n")
                    failures += failure is not None
    return 1 if failures else 0


def parse_arguments(argv):
    """Returns the parsed command line. The arguments after `--` become cc_args."""
    split = argv.index("--") if "--" in argv else len(argv)
    parser = argparse.ArgumentParser(prog="corpus.py", description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("list", help="print each program, and why any is skipped")
    check = commands.add_parser("check", help="compile and run programs, and compare each result",
                                epilog="Arguments after -- go to cc.")
    check.add_argument("programs", nargs="*", metavar="PROGRAM", help="programs to check (default: all)")
    check.add_argument("-O", dest="levels", type=int, choices=LEVELS, action="append",
                       help="repeatable optimization level (default: 0, 1 and 2)")
    check.add_argument("--keep", action="store_true", help="write the IL to ./corpus/")
    check.add_argument("--pepp-term", default=os.environ.get("PEPP_TERM", "pepp-term"), help="pepp-term executable")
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
    return check_programs([p for p in programs if not arguments.programs or p.name in arguments.programs], arguments)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
