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

"""Compile and run GCC's torture tests. A test passes if it exits with status 0. With -c, it passes if cc compiles it.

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

torture prints SKIP for each test that it does not run on a target, with the reason:
  - dg-require-effective-target requires a property missing from the target (e.g., int32plus on Pep/10)
  - the dg-do selector lists only other processors and properties missing from the target
  - torture.json lists the test for the target, by directory and name (e.g., compile/pr37433)

With -c, a test with a dg-error directive for the target passes only if cc rejects it with a diagnostic. torture ignores
the expected message and line.

With -c, torture assembles each Pep/10 test and writes the IL of each rv32 test, since rv32 has no backend. It ignores
--emu and --each-pass.

cc compiles each test with the -std flag of its dg-options or dg-additional-options. A test with
dg-add-options stack_size also gets a definition of STACK_SIZE.

tacemu runs the programs of both targets. It reports a call of abort, or of exit with a status other than 0, as
`@_exit ^failure: trap`, and a call of a function missing from core/crt/libc as `has no definition`.

The exit code is 0 if every test passes or is skipped.
"""

import argparse
import collections
import concurrent.futures
import functools
import json
import os
import pathlib
import re
import sys
import tempfile

from check import CHECKED_LEVELS, add_level_options, check_each_pass, check_program
from manifest import Program
from term import HERE, CommandFailed, add_pepp_term, build_libc, run_pepp

TARGETS = ["rv32", "pep10"]
HEADER = HERE / "torture.h"
SKIP_LIST = HERE / "torture.json"
# The effective targets of GCC's lib/target-supports.exp missing from each target. torture assumes it has the others.
MISSING_EFFECTIVE_TARGETS = {
    "rv32": {"int128", "llp64", "lp64"},
    "pep10": {"int128", "int32", "int32plus", "llp64", "lp64", "ptr32plus", "size20plus", "size32plus"},
}
# Skips the function that cc's backend, or tacemu for an undefined symbol, prints before a message.
ERROR = re.compile(r"^(?:.*?: error: (?:in function '[^']*': |@\S+ \^\S+: (?=@))?|(?=internal compiler error: ))(.*)",
                   re.M)
STANDARD_FLAG = re.compile(r"-std=\w+")
# The text of a Tcl list with braces nested up to three deep.
TCL_LIST = r'(?:"[^"]*"|[^{}"])*'
for _ in range(3): TCL_LIST = rf'(?:"[^"]*"|[^{{}}"]|\{{{TCL_LIST}\}})*'
TCL_WORD = re.compile(rf'"([^"]*)"|\{{({TCL_LIST})\}}|([^\s{{}}"]+)')
DIRECTIVE = re.compile(rf"\{{\s*(dg-{TCL_LIST})\}}")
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


def tcl_words(text):
    """Returns the words of a Tcl list without their quotes or braces."""
    return [match[match.lastindex] for match in TCL_WORD.finditer(text)]


@functools.cache
def directives(source):
    """Returns the words of each DejaGnu directive in a file."""
    # Some tests contain bytes that are not UTF-8.
    return [tcl_words(match[1]) for match in DIRECTIVE.finditer(source.read_text(errors="replace"))]


def selects_target(selector, target):
    """Returns true if the target has a listed property, or lacks the one after a leading !. Exits on && or other !."""
    words = tcl_words(selector)
    # Only a target triplet has a hyphen (e.g., powerpc-*-*), and torture matches no triplet against rv32 or pep10.
    if words == [selector]: return "-" not in selector and selector not in MISSING_EFFECTIVE_TARGETS[target]
    if words[0] == "!" and len(words) == 2: return not selects_target(words[1], target)
    if "&&" in words or "!" in words: sys.exit(f"corpus: torture does not support the selector {selector}")
    return any(selects_target(word, target) for word in words if word != "||")


def target_selector(argument):
    """Returns the selector of a directive's { target SELECTOR } argument, or None."""
    keyword, *selector = argument.split(maxsplit=1)
    return selector[0].strip() if keyword == "target" else None


def skip_reason(test, target, listed_reasons):
    """Returns why torture skips the test on the target, or None."""
    for directive in directives(test.source):
        match directive:
            # torture ignores a requirement limited by a selector (e.g., { target x86 }).
            case ["dg-require-effective-target", name] if name in MISSING_EFFECTIVE_TARGETS[target]:
                return f"requires {name}"
            case ["dg-do", _, argument] if selector := target_selector(argument):
                if not selects_target(selector, target): return f"dg-do selects {selector}"
    return listed_reasons.get(f"{test.source.resolve().parent.name}/{test.name}")


def expects_error(test, target):
    """Returns true if a dg-error directive of the test applies to the target."""
    for directive in directives(test.source):
        match directive:
            case ["dg-error", _] | ["dg-error", _, _]: return True
            case ["dg-error", _, _, argument, *_] if selector := target_selector(argument):
                if selects_target(selector, target): return True
    return False


def test_flags(test):
    """Returns the flags of cc requested by the test's dg- directives."""
    flags = []
    for directive in directives(test.source):
        match directive:
            case ["dg-options" | "dg-additional-options", options, *_]: flags += STANDARD_FLAG.findall(options)[:1]
            case ["dg-add-options", "stack_size"]: flags.append(STACK_SIZE_FLAG)
    return flags


def compile_test(test, level, out, arguments):
    """Compiles the test at the level into the output directory. Returns the failure, or None."""
    output = out / f"{test.name}.O{level}"
    output_flags = ["-c", "-o", f"{output}.o"] if arguments.target == "pep10" else ["--emit-tac", f"{output}.pept"]
    failure = None
    try:
        run_pepp(arguments.pepp_term, ["cc", f"-O{level}", *arguments.cc_args, *output_flags, test.source], quiet=True)
    except CommandFailed as error:
        failure = str(error)
    if not expects_error(test, arguments.target): return failure
    elif verdict_of(failure) == "UNSUPPORTED": return None
    return failure or "cc compiled a test with a dg-error directive"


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
    """Runs the tests for one target, and returns whether every test passes or is skipped."""
    arguments = argparse.Namespace(**vars(arguments))
    arguments.target = target
    arguments.extra_modules = build_libc(out, arguments, "-march", target)
    include_flags = [] if arguments.compile else ["-include", HEADER]
    arguments.cc_args = ["-march", target, "-w", *include_flags, *arguments.cc_args]
    arguments.emu = arguments.emu and target == "pep10"
    verdicts, errors = collections.Counter(), collections.Counter()
    listed_reasons = json.loads(SKIP_LIST.read_text())[target]
    reasons = [skip_reason(test, target, listed_reasons) for test in tests]
    for test, reason in zip(tests, reasons):
        if reason: print(f"SKIP: {test.name} -march {target}: {reason}")
    verdicts["SKIP"] = len(tests) - reasons.count(None)
    tests = [test for test, reason in zip(tests, reasons) if not reason]
    for test, failures in zip(tests, pool.map(lambda test: run_test(test, out, arguments), tests)):
        verdicts[print_verdicts(test, target, failures)] += 1
        errors.update({first_error(failure) for failure in failures.values() if failure})
    print(f"{target}:", ", ".join(f"{count} {verdict}" for verdict, count in sorted(verdicts.items())))
    for error, count in errors.most_common(): print(f"{count:6} {error}")
    return verdicts.total() == verdicts["PASS"] + verdicts["SKIP"]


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
