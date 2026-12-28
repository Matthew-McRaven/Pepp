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

"""Compile and run GCC's torture tests. A test passes if it exits with status 0, or, with -c, if cc compiles it.

  python3 test/corpus torture DIRECTORY/*.c          run each test at -O0 and -O1, for rv32 and Pep/10
  python3 test/corpus torture pr34154.c -march pep10 -O 1 --each-pass
                                                     report the first optional pass that makes a test fail
  python3 test/corpus torture DIRECTORY/*.c --emu    also run the Pep/10 programs on the simulator
  python3 test/corpus torture -c DIRECTORY/*.c       compile each test, but run none (e.g., gcc.c-torture/compile)
  python3 test/corpus torture pr34154.c -- --verify-each
                                                     pass the flags after -- to cc

For a failed test, torture prints FAIL and the command's output. If cc rejects the test, it prints UNSUPPORTED and the
first error. An internal compiler error or a crash is a FAIL. For each target, torture ends by counting the tests by
verdict and by first error.

With -c, torture assembles each Pep/10 test and writes the IL of each rv32 test, since rv32 has no backend. It ignores
--emu and --each-pass.

cc compiles each test with the -std flag of its dg-options or dg-additional-options. A test with
dg-add-options stack_size also gets a definition of STACK_SIZE.

tacemu runs the programs of both targets. It reports a call of abort, or of exit with a status other than 0, as
`@_exit ^failure: trap`, and a call of a function missing from core/crt/libc as `has no definition`.

The exit code is 0 if every test passes.
"""

import argparse
import collections
import concurrent.futures
import functools
import os
import pathlib
import re
import tempfile

from check import CHECKED_LEVELS, add_level_options, check_each_pass, check_program
from manifest import Program
from term import HERE, CommandFailed, add_pepp_term, build_libc, run_pepp

TARGETS = ["rv32", "pep10"]
HEADER = HERE / "torture.h"
# Skips the function that cc's backend, or tacemu for an undefined symbol, prints before a message.
ERROR = re.compile(r"^(?:.*?: error: (?:in function '[^']*': |@\S+ \^\S+: (?=@))?|(?=internal compiler error: ))(.*)",
                   re.M)
STANDARD_FLAG = re.compile(r"\bdg-(?:additional-)?options\s.*?(-std=\w+)")
STACK_SIZE = re.compile(r"\bdg-add-options\s+stack_size\b")
# Must not exceed the size of malloc's heap, since 960521-1 allocates STACK_SIZE bytes.
STACK_SIZE_FLAG = "-DSTACK_SIZE=1024"


def first_error(failure):
    """Returns the first error message in the failure, or the failure's first line if it has none."""
    match = ERROR.search(failure)
    return match[1] if match else failure.partition("\n")[0]


def verdict_of(failure):
    if failure is None: return "PASS"
    # A sanitizer also exits with 1, so require a diagnostic from cc.
    return "UNSUPPORTED" if "cc exited with 1\n" in failure and ": error: " in failure else "FAIL"


def test_flags(test):
    """Returns the flags of cc requested by the test's dg- directives."""
    # Some tests contain bytes that are not UTF-8.
    text = test.source.read_text(errors="replace")
    match = STANDARD_FLAG.search(text)
    flags = [match[1]] if match else []
    if STACK_SIZE.search(text): flags.append(STACK_SIZE_FLAG)
    return flags


def compile_test(test, level, out, arguments):
    """Compiles the test at the level into the output directory. Returns the failure, or None."""
    output = out / f"{test.name}.O{level}"
    output_flags = ["-c", "-o", f"{output}.o"] if arguments.target == "pep10" else ["--emit-tac", f"{output}.pept"]
    try:
        run_pepp(arguments.pepp_term, ["cc", f"-O{level}", *arguments.cc_args, *output_flags, test.source], quiet=True)
    except CommandFailed as error:
        return str(error)
    return None


def run_test(test, out, arguments):
    """Returns a dict from each level run to its failure, or None."""
    if arguments.compile: check = compile_test
    elif arguments.each_pass: check = check_each_pass
    else: check = functools.partial(check_program, quiet=True)
    # Tests run in parallel, so each needs its own flags.
    arguments = argparse.Namespace(**vars(arguments))
    arguments.cc_args = [*test_flags(test), *arguments.cc_args]
    failures = {}
    for level in arguments.levels or CHECKED_LEVELS:
        failures[level] = check(test, level, out, arguments)
        # A test must pass at every level, so one rejection settles its verdict.
        if verdict_of(failures[level]) == "UNSUPPORTED": break
    return failures


def print_verdicts(test, target, failures):
    """Prints a verdict per level, and returns the verdict of the whole test."""
    verdicts = {level: verdict_of(failure) for level, failure in failures.items()}
    for level, verdict in verdicts.items():
        line = f"{verdict}: {test.name} -march {target} -O{level}"
        if verdict == "UNSUPPORTED": print(f"{line}: {first_error(failures[level])}")
        else: print(line, *[failures[level]] if failures[level] else [], sep="\n")
    return next((verdict for verdict in ("UNSUPPORTED", "FAIL") if verdict in verdicts.values()), "PASS")


def run_target(tests, target, out, pool, arguments):
    """Runs the tests for one target, and returns whether every test passes."""
    arguments = argparse.Namespace(**vars(arguments))
    arguments.target = target
    arguments.extra_modules = build_libc(out, arguments, "-march", target)
    include_flags = [] if arguments.compile else ["-include", HEADER]
    arguments.cc_args = ["-march", target, "-w", *include_flags, *arguments.cc_args]
    arguments.emu = arguments.emu and target == "pep10"
    verdicts, errors = collections.Counter(), collections.Counter()
    for test, failures in zip(tests, pool.map(lambda test: run_test(test, out, arguments), tests)):
        verdicts[print_verdicts(test, target, failures)] += 1
        errors.update({first_error(failure) for failure in failures.values() if failure})
    print(f"{target}:", ", ".join(f"{count} {verdict}" for verdict, count in sorted(verdicts.items())))
    for error, count in errors.most_common(): print(f"{count:6} {error}")
    return verdicts.total() == verdicts["PASS"]


def run_torture(arguments):
    tests = [Program(name=file.stem, source=file, result=0, skip=None, benchmark=False) for file in arguments.files]
    with tempfile.TemporaryDirectory() as scratch, concurrent.futures.ThreadPoolExecutor(arguments.jobs) as pool:
        passed = [run_target(tests, target, pathlib.Path(scratch, target), pool, arguments)
                  for target in arguments.targets or TARGETS]
    return 0 if all(passed) else 1


def add_parser(commands):
    parser = commands.add_parser("torture", help="compile and run GCC's torture tests", description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("files", nargs="+", type=pathlib.Path, metavar="FILE", help="tests to run")
    add_pepp_term(parser)
    parser.add_argument("-march", dest="targets", choices=TARGETS, action="append",
                        help="repeatable target (default: rv32 and pep10)")
    add_level_options(parser)
    parser.add_argument("-c", dest="compile", action="store_true", help="compile each test, but do not run it")
    parser.add_argument("--emu", action="store_true", help="also run the Pep/10 programs on the simulator")
    parser.add_argument("-j", "--jobs", type=int, metavar="N", default=os.cpu_count(),
                        help="tests to run in parallel (default: one per CPU)")
    parser.set_defaults(run=run_torture, keep=False)
